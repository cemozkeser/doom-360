#!/usr/bin/env python3
"""Plays DOOM on a simulated camera: a sparse file stands in for /dev/mem.

Needs build/doom-host (tools/build.sh host) and build/freedoom1.wad. Runs card/bootup.sh
exactly as the camera would and checks: controls, that nothing outside the screen and the
two gate bytes is changed, that everything is put back, and that the safety stops work.
"""
import math, mmap, os, pathlib, random, re, shutil, struct, subprocess, sys, tempfile, time
ROOT = pathlib.Path(__file__).resolve().parent.parent
SERIAL = "IRBEN0000SIMULATED"
LCD, GYRO, BTN = 0x16EF4A8, 0x198DA60, 0x198D724
TOUCH_EV, TOUCH_Y = 0x33FD85C + 0x10000 - 0x70, 0x3B5B430
GATE_BTN, GATE_TP = 0x2F08A20, 0x38A2700
BUF = (0x6248FB00, 0x62507B80, 0x6257FC00); SZ = 245760
FW = [(int(a, 16), int(w, 16)) for a, w in re.findall(r"\{ (0x\w+)u, (0x\w+)u \}", (ROOT / "src/firmware_check.h").read_text())]
fails = []

def check(name, ok, info=""):
    print(("ok    " if ok else "FAIL  ") + name, info)
    if not ok: fails.append(name)

class Camera:
    def __init__(self, bad_fw=False, serial=SERIAL, conf=""):
        self.t = pathlib.Path(tempfile.mkdtemp()); self.f = open(self.t / "mem", "w+b"); self.f.truncate(0x7A000000)
        self.m = m = mmap.mmap(self.f.fileno(), 0x7A000000)
        for a, w in FW: struct.pack_into("<I", m, a, w)
        if bad_fw: struct.pack_into("<I", m, FW[7][0], 0)
        for o, v in ((0, 31), (4, 31), (32, 256), (36, 240), (56, 256), (60, 240), (40, BUF[1]), (44, BUF[2]), (64, BUF[0])):
            struct.pack_into("<I", m, LCD + o, v)
        rnd = random.Random(1)
        for b in BUF: m[b - 4096:b + SZ + 4096] = rnd.randbytes(SZ + 8192)
        m[BTN] = 1; m[GATE_TP] = 1
        for a in (GATE_BTN - 1, GATE_BTN + 1, GATE_TP - 1, GATE_TP + 1): m[a] = 0x5A
        self.screen = self.shot(); self.n = 0; self.fire = self.power = 0; self.yaw = 0.0; self.touch = None
        sd = self.sd = self.t / "sd"; (sd / "doom").mkdir(parents=True); (self.t / "tmp").mkdir(); (self.t / "bin").mkdir()
        shutil.copy(ROOT / "build/doom-host", sd / "doom/doom"); os.symlink(ROOT / "build/freedoom1.wad", sd / "doom/freedoom1.wad")
        # CRLF on purpose: people edit this file on Windows
        (sd / "doom/doom.conf").write_bytes(f'SERIAL="{serial}"\r\nDELAY=0\r\n{conf}'.encode())
        (self.t / "mtd8").write_bytes(b"\0\xff\0" + SERIAL.encode() + b"\0" * 9)
        dm = self.t / "bin/devmem"; dm.write_text(f"""#!{sys.executable}
import sys
a, w = int(sys.argv[1], 0), int(sys.argv[2]) // 8
f = open({str(self.t / 'mem')!r}, "r+b"); f.seek(a)
if len(sys.argv) > 3: f.write(int(sys.argv[3], 0).to_bytes(w, "little"))
else: print("0x%0*X" % (w * 2, int.from_bytes(f.read(w), "little")))
"""); dm.chmod(0o755)
        env = dict(os.environ, PATH=f"{self.t / 'bin'}:{os.environ['PATH']}", SD=str(sd), TMP=str(self.t / "tmp"), MTD8=str(self.t / "mtd8"), MEMDEV=str(self.t / "mem"), DOOM_LOGMS="300")
        subprocess.run(["sh", str(ROOT / "card/bootup.sh")], env=env, check=True)
    def shot(self): return [bytes(self.m[b - 4096:b + SZ + 4096]) for b in BUF]
    def tick(self):
        self.n += 1; i = self.n % 3; q = GYRO + 0xB48 + i * 56; c, s, m = math.cos(.3), math.sin(.3), self.m
        struct.pack_into("<I", m, q, self.n * 16); struct.pack_into("<6d", m, q + 8, 0, c, s, 0, self.yaw * c, self.yaw * s); m[GYRO + 0xB40] = i
        v, = struct.unpack_from("<H", m, BTN + 0x60); struct.pack_into("<H", m, BTN + 0x60, min(v + 1, 60000) if self.fire else 0)
        struct.pack_into("<H", m, BTN + 0x5A, 9 if self.power else 0)
        if self.touch: x, y = self.touch; struct.pack_into("<2I", m, TOUCH_Y, y, x); struct.pack_into("<5I", m, TOUCH_EV, 0, 5, x, y, 1)
        else: struct.pack_into("<I", m, TOUCH_EV + 16, 0)
    def go(self, sec, **k):
        self.__dict__.update(k); e = time.time() + sec
        while time.time() < e: self.tick(); time.sleep(.016)
    def log(self, final=False):
        p = self.sd / "doom/log.txt" if final else self.t / "tmp/doom.log"; return p.read_text() if p.exists() else ""
    def state(self):
        L = re.findall(r"pos (-?\d+) (-?\d+) angle (\d+) hp (\d+) ammo (\d+) weapon (\d+) use (\d+)", self.log()); return [int(x) for x in L[-1]] if L else None
    def wait_end(self, sec=12):
        e = time.time() + sec
        while time.time() < e and not self.log(True): self.tick(); time.sleep(.02)
        return self.log(True)
    def intact(self):
        ok = self.shot() == self.screen and self.m[GATE_BTN] == 0 and self.m[GATE_TP] == 1
        return ok and all(self.m[a] == 0x5A for a in (GATE_BTN - 1, GATE_BTN + 1, GATE_TP - 1, GATE_TP + 1))
    def close(self): self.m.close(); self.f.close(); shutil.rmtree(self.t, ignore_errors=True)

def play():
    c = Camera(); e = time.time() + 15
    while c.state() is None and time.time() < e: c.go(.1)
    c.go(.6); a = c.state(); check("game starts", a is not None and a[3] == 100, a)
    check("gates closed", (c.m[GATE_BTN], c.m[GATE_TP]) == (1, 0))
    c.go(1.5, yaw=-math.radians(24)); c.go(.8, yaw=0.0); b = c.state(); check("turn camera right 36 deg = 90 deg right", abs(b[2] - 270) < 6, b)
    c.go(1.5, yaw=math.radians(24)); c.go(.8, yaw=0.0); b = c.state(); check("turn back", b[2] < 6 or b[2] > 354, b)
    c.go(.1, touch=(120, 200)); c.go(.9, touch=(120, 165)); c.go(.9, touch=None); d = c.state(); check("swipe up walks forward", d[0] > b[0] + 60, d)
    c.go(.1, touch=(120, 100)); c.go(.7, touch=(120, 135)); c.go(.9, touch=None); b = c.state(); check("swipe down walks back", b[0] < d[0] - 40, b)
    c.go(.8, fire=1); c.go(.8, fire=0); d = c.state(); check("RECORD fires", d[4] < b[4], d)
    c.go(.05, touch=(60, 100)); c.go(.1, touch=(160, 102)); c.go(1.2, touch=None); b = c.state(); check("sideways swipe changes weapon", b[5] != d[5], b)
    c.go(.12, touch=(100, 100)); c.go(.6, touch=None); d = c.state(); check("tap uses", d[6] == b[6] + 1, d)
    for n, (old, new) in enumerate(zip(c.screen, c.shot())):
        bad = sum(old[i:i+4] != new[i:i+4] and not (0 <= i - 4096 < SZ and (i - 4096) // 4 % 256 < 240) for i in range(0, len(old), 4))
        check(f"buffer {n}: no write outside the visible screen", bad == 0)
    c.go(.3, power=1); L = c.wait_end(); check("power button quits", "power button" in L and "exit=0" in L); check("screen and gates restored", c.intact()); c.close()

def killed():
    c = Camera(); e = time.time() + 15
    while c.state() is None and time.time() < e: c.go(.1)
    subprocess.run(["pkill", "-9", "-f", str(c.t / "none")]); subprocess.run(["pkill", "-9", "-x", "doom"])
    L = c.wait_end(); check("DOOM killed: launcher reopens the camera inputs", c.m[GATE_BTN] == 0 and c.m[GATE_TP] == 1 and "reopened" in L); c.close()

def stops():
    for name, kw, text in (("wrong firmware", dict(bad_fw=True), "not firmware"), ("wrong serial", dict(serial="IRBEN9999OTHERONE"), "does not have serial"), ("no serial set", dict(serial=""), "set SERIAL")):
        c = Camera(**kw); L = c.wait_end(); check(name + ": stops without writing", text in L and c.intact()); c.close()
    c = Camera(conf="PLAY_SECONDS=2\r\n"); L = c.wait_end(); check("time limit", "time is up" in L and c.intact()); c.close()

if __name__ == "__main__":
    stops(); killed(); play()
    print("\nALL PASSED" if not fails else f"\n{len(fails)} FAILED: {fails}"); sys.exit(bool(fails))
