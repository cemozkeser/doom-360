/* doomgeneric platform layer for the Insta360 ONE RS (firmware v2.0.11.4_build3).
 *
 * Runs on the camera's Linux core and draws straight into the RTOS on-screen-display
 * buffers through /dev/mem. RAM only; nothing here touches flash.
 * How it works and where the addresses come from: docs/HARDWARE.md
 *
 * Copyright (C) 2026 the oners-doom authors. GPL-2.0-or-later, like doomgeneric.
 *
 * RTOS memory is only accessed with aligned word/byte accesses, never memcpy.
 * Old 32-bit time syscalls are called directly: kernel 4.9 lacks the time64 ones. */
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "doomgeneric.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "firmware_check.h"
/* Inputs: read-only, except the two gate bytes. */
#define GYRO 0x198DA60u
#define BTN  0x198D724u
#define TPY  0x3B5B430u                 /* y, then x at +4 */
#define TPEV (0x33FD85Cu + 0x10000u - 0x70u)   /* touch event on the touch task stack */
#define GATE_BTN 0x2F08A20u             /* stock "button block": 1 = camera ignores buttons */
#define GATE_TP  0x38A2700u             /* stock "GUI ready": 0 = camera GUI ignores touches */
#define CH   0x16EF4A8u
#define SZ   245760u
#define LOA  0x04300000u
#define HIA  0x7A000000u
#define OW 240
#define OH 180
#define TOP 30
typedef volatile uint32_t vu32;
static vu32 *st, *buf[3];
static uint32_t pa[3], frame[61440], next[61440], saved[3][61440];
/* Our pixels carry alpha 0xFD: opaque on screen, but a value the camera GUI does not use,
 * so one glance tells whether the GUI has drawn over us. */
#define MINE 0xFD000000u
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int guard_on; static uint32_t n_fix;
static int fd = -1, armed;
static volatile sig_atomic_t quit;
static uint32_t t_start, t_limit, t_tick, n_frames, n_last, blit_ms;
static vu32 *gy_, *bt_, *tp_, *ev_;
static volatile uint8_t *g_btn, *g_tp; static int gated;
static double yaw_acc, gain = 2.5; static uint32_t last_tick, n_gyro;      /* yaw_acc: degrees, under lock */
static int t_down, t_x0, t_y0, t_x, t_y; static uint32_t t_t0, t_up;       /* touch tracker, under lock */
static int n_use;
static int in_walk, in_fire, in_power, ev_tap, ev_weapon;                  /* results, under lock */
static unsigned char kq[64]; static int kh, kt, held[4];
static uint16_t cx[OW], cy[OH]; static uint8_t fx[OW], fy[OH];

static uint32_t ms(void) {
#ifdef __arm__
    struct { int32_t s, n; } t; syscall(263, 1, &t); return (uint32_t)t.s * 1000u + (uint32_t)t.n / 1000000u;
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
#endif
}
void DG_SleepMs(uint32_t m) {
#ifdef __arm__
    struct { int32_t s, n; } t = { (int32_t)(m / 1000), (int32_t)(m % 1000) * 1000000 }; syscall(162, &t, 0);
#else
    usleep(m * 1000);
#endif
}
uint32_t DG_GetTicksMs(void) { return ms(); }
static int same(void) { return st[16] == pa[0] && st[10] == pa[1] && st[11] == pa[2] && st[8] == 256 && st[9] == 240 && (st[1] & 255) == 31; }
static void blit(int i) {
    for (int y = 0; y < 240; y++) { vu32 *d = buf[i] + y * 256; const uint32_t *f = frame + y * 256; for (int x = 0; x < 240; x++) d[x] = f[x]; }
}
/* The GUI repaints its (transparent) layer about once a second. Look every 1 ms and
 * put our picture back at once, instead of waiting for the next DOOM frame. */
static double rdd(vu32 *p) { union { uint32_t w[2]; double d; } u; u.w[0] = p[0]; u.w[1] = p[1]; return u.d; }
static void poll_inputs(void) {
    uint32_t now = ms(), i = gy_[0xB40 / 4] & 255;
    if (i < 3) {                                                            /* ring of three samples */
        vu32 *q = gy_ + (0xB48 + i * 56) / 4; uint32_t tick = q[0]; double v[6];
        for (int k = 0; k < 6; k++) v[k] = rdd(q + 2 + k * 2);
        if (tick && tick != last_tick && q[0] == tick) {
            uint32_t dt = tick - last_tick; last_tick = tick;
            double n = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
            if (dt < 200 && n > 0.1 && n < 16) {                            /* turn rate around "up", any tilt */
                double w = (v[3] * v[0] + v[4] * v[1] + v[5] * v[2]) / __builtin_sqrt(n);
                if (w > 0.03 || w < -0.03) yaw_acc += w * 57.2958 * dt / 1000.0;
            }
            n_gyro++;
        }
    }
    in_power = (bt_[0x58 / 4] >> 16) > 2;                                   /* held-time counters */
    in_fire = (bt_[0x60 / 4] & 0xFFFF) > 0;
    if ((ev_[1] & 255) == 5) {
        int st = ev_[4] & 255, x = (int)tp_[1], y = (int)tp_[0];
        if (st == 1 && x >= 0 && x < 240 && y >= 0 && y < 240) {
            if (!t_down) { t_down = 1; t_x0 = x; t_y0 = y; t_t0 = now; }
            t_x = x; t_y = y; t_up = 0;
        } else if (st == 0 && t_down && !t_up) t_up = now ? now : 1;
    }
    if (t_down) {
        int dy = t_y0 - t_y, dx = t_x - t_x0;
        in_walk = dy > 70 ? 2 : dy > 18 ? 1 : dy < -18 ? -1 : 0;
        if (t_up && now - t_up > 60) {                                      /* finger really gone */
            t_down = 0; in_walk = 0;
            if (dx > 60 && dy < 50 && dy > -50) ev_weapon = 1;
            else if (dx < -60 && dy < 50 && dy > -50) ev_weapon = -1;
            else if (dx < 14 && dx > -14 && dy < 14 && dy > -14 && now - t_t0 < 500) ev_tap++;
        }
    }
}
static void gates(int on) {
    if (on) {
        if (*g_btn == 0 && *g_tp == 1) { *g_btn = 1; *g_tp = 0; gated = 1; }
        printf("camera input gates: %s (now btn %u, touch %u)\n", gated ? "closed" : "NOT closed, unexpected values", *g_btn, *g_tp);
    } else if (gated) { *g_btn = 0; *g_tp = 1; gated = 0; printf("camera input gates open again (btn %u, touch %u)\n", *g_btn, *g_tp); }
    fflush(stdout);
}
static void *guard(void *u) {
    (void)u;
    while (guard_on) {
        pthread_mutex_lock(&lock);
        if (guard_on) poll_inputs();
        if (guard_on && same()) for (int i = 0; i < 3; i++) {
            int hit = 0;
            for (int k = 0; k < 24 && !hit; k++) hit = (buf[i][(k * 10 + 3) * 256 + (k * 97 + 11) % 240] >> 24) != (MINE >> 24);
            if (hit) { blit(i); if (i) n_fix++; }
        }
        pthread_mutex_unlock(&lock);
        DG_SleepMs(1);
    }
    return 0;
}
static void restore(void) {
    if (!armed) return;
    armed = 0; pthread_mutex_lock(&lock); guard_on = 0; pthread_mutex_unlock(&lock);
    gates(0);
    if (!same()) { puts("screen buffers moved: not restoring"); return; }
    for (int i = 0; i < 3; i++) for (int k = 0; k < 61440; k++) if ((k & 255) < 240) buf[i][k] = saved[i][k];
    puts("screen restored"); fflush(stdout);
}
static void on_sig(int s) { (void)s; quit = 1; }
static void die(const char *m) { printf("STOP: %s\n", m); fflush(stdout); exit(3); }
static vu32 *map(uint32_t a, uint32_t len) {
    uint32_t off = a & 4095; uint8_t *p = mmap(0, len + off, PROT_READ | PROT_WRITE, MAP_SHARED, fd, a - off);
    return p == MAP_FAILED ? 0 : (vu32 *)(p + off);
}
void DG_Init(void) {
    const char *dev = getenv("MEMDEV"), *lim = getenv("DOOM_SECONDS");
    if ((fd = open(dev ? dev : "/dev/mem", O_RDWR | O_SYNC)) < 0) die("cannot open /dev/mem");
    for (unsigned i = 0; i < sizeof FIRMWARE / sizeof *FIRMWARE; i++) {
        vu32 *p = map(FIRMWARE[i].addr, 4);
        if (!p || *p != FIRMWARE[i].word) { printf("mismatch at %08x\n", FIRMWARE[i].addr); die("this is not firmware v2.0.11.4_build3"); }
        munmap((void *)((uintptr_t)p & ~(uintptr_t)4095), 4096);
    }
    if (!(st = map(CH, 0x80))) die("cannot map the LCD struct");
    pa[0] = st[16]; pa[1] = st[10]; pa[2] = st[11];
    if ((st[0] & 255) != 31 || (st[1] & 255) != 31 || st[8] != 256 || st[9] != 240 || st[14] != 256 || st[15] != 240) die("LCD struct not as expected");
    for (int i = 0; i < 3; i++) {
        if ((pa[i] & 63) || pa[i] < LOA || pa[i] > HIA - SZ) die("bad buffer address");
        for (int j = 0; j < i; j++) if ((pa[i] > pa[j] ? pa[i] - pa[j] : pa[j] - pa[i]) < SZ) die("buffers overlap");
    }
    for (int i = 0; i < 3; i++) { if (!(buf[i] = map(pa[i], SZ))) die("cannot map a screen buffer"); for (int k = 0; k < 61440; k++) saved[i][k] = buf[i][k]; }
    for (int k = 0; k < 61440; k++) frame[k] = next[k] = MINE;
    for (int i = 0; i < OW; i++) { int p = ((2 * i + 1) * 320 * 128 / OW) - 128; if (p < 0) p = 0; cx[i] = p >> 8; fx[i] = p & 255; if (cx[i] >= 319) { cx[i] = 318; fx[i] = 255; } }
    for (int i = 0; i < OH; i++) { int p = ((2 * i + 1) * 200 * 128 / OH) - 128; if (p < 0) p = 0; cy[i] = p >> 8; fy[i] = p & 255; if (cy[i] >= 199) { cy[i] = 198; fy[i] = 255; } }
    gy_ = map(GYRO, 0xC80); bt_ = map(BTN, 0x80); tp_ = map(TPY, 8); ev_ = map(TPEV, 0x20);
    g_btn = (volatile uint8_t *)map(GATE_BTN, 4); g_tp = (volatile uint8_t *)map(GATE_TP, 4);
    if (!gy_ || !bt_ || !tp_ || !ev_ || !g_btn || !g_tp) die("cannot map the inputs");
    if ((bt_[0] & 255) != 1) die("button driver not as expected");
    if (getenv("DOOM_GAIN")) gain = atof(getenv("DOOM_GAIN"));
    armed = 1; atexit(restore); gates(1); guard_on = 1; { pthread_t t; if (pthread_create(&t, 0, guard, 0)) die("no guard thread"); } signal(SIGTERM, on_sig); signal(SIGINT, on_sig); signal(SIGHUP, on_sig);
    t_start = t_tick = ms(); t_limit = lim ? (uint32_t)atoi(lim) * 1000u : 0;
    printf("LCD ready: work=%08x b0=%08x b1=%08x\n", pa[0], pa[1], pa[2]); fflush(stdout);
}
static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t f) {
    uint32_t rb = (((a & 0xFF00FF) * (256 - f) + (b & 0xFF00FF) * f) >> 8) & 0xFF00FF;
    uint32_t g = (((a & 0x00FF00) * (256 - f) + (b & 0x00FF00) * f) >> 8) & 0x00FF00;
    return rb | g;
}
void DG_DrawFrame(void) {
    const uint32_t *s = (const uint32_t *)DG_ScreenBuffer;
    int pw; pthread_mutex_lock(&lock); pw = in_power; pthread_mutex_unlock(&lock);
    if (pw) { puts("power button: leaving DOOM"); exit(0); }
    if (quit || (t_limit && ms() - t_start > t_limit)) { puts("time is up"); exit(0); }
    if (!same()) die("screen buffers moved");
    for (int r = 0; r < OH; r++) {
        const uint32_t *l0 = s + cy[r] * 320, *l1 = l0 + 320; uint32_t v = fy[r];
        for (int c = 0; c < OW; c++) {
            int x = cx[c]; uint32_t h = fx[c];
            next[c * 256 + 239 - TOP - r] = MINE | mix(mix(l0[x], l0[x + 1], h), mix(l1[x], l1[x + 1], h), v);
        }
    }
    uint32_t q = ms();
    pthread_mutex_lock(&lock);
    memcpy(frame, next, sizeof frame);          /* ordinary RAM */
    for (int i = 0; i < 3; i++) blit(i);
    pthread_mutex_unlock(&lock);
    blit_ms += ms() - q; n_frames++;
    if (ms() - t_tick >= (getenv("DOOM_LOGMS") ? (uint32_t)atoi(getenv("DOOM_LOGMS")) : 5000u)) {
        printf("%u s: %.1f fps, blit %.1f ms, GUI repaints undone %u, gyro %u, pos %d %d angle %u hp %d ammo %d weapon %d use %d\n", (ms() - t_start) / 1000, (n_frames - n_last) * 1000.0 / (ms() - t_tick), (double)blit_ms / (n_frames - n_last), n_fix, n_gyro, players[0].mo ? players[0].mo->x >> 16 : 0, players[0].mo ? players[0].mo->y >> 16 : 0, players[0].mo ? (unsigned)(players[0].mo->angle / 11930465u) : 0, players[0].health, players[0].ammo[0], (int)players[0].readyweapon, n_use);
        fflush(stdout); t_tick = ms(); n_last = n_frames; blit_ms = 0;
    }
}
static void key(int down, unsigned char k) { if ((kt + 2) % 64 == kh) return; kq[kt] = (unsigned char)down; kq[kt + 1] = k; kt = (kt + 2) % 64; }
static void hold(int slot, unsigned char k, int want) { if (held[slot] != want) { held[slot] = want; key(want, k); } }
extern int mousex;
static void feed(void) {
    static int use_t, wp_t; static unsigned char wp_k; double yaw = 0; int walk, fire, tap, wp;
    pthread_mutex_lock(&lock);
    walk = in_walk; fire = in_fire; tap = ev_tap; ev_tap = 0; wp = ev_weapon; ev_weapon = 0; yaw = yaw_acc; yaw_acc = 0;
    pthread_mutex_unlock(&lock);
    int play = gamestate == GS_LEVEL && !menuactive && !demoplayback, dead = play && players[0].playerstate == PST_DEAD;
    if (menuactive) { static int f; if (fire && !f) { key(1, KEY_ENTER); key(0, KEY_ENTER); } f = fire; fire = 0; }
    hold(0, KEY_UPARROW, walk > 0); hold(1, KEY_DOWNARROW, walk < 0); hold(2, KEY_RSHIFT, walk == 2);
    hold(3, KEY_FIRE, fire && !dead);
    if (tap || (dead && fire && !use_t)) { if (!use_t) { key(1, KEY_USE); n_use++; } use_t = 6; }
    else if (use_t && !--use_t) key(0, KEY_USE);
    if (wp_t && !--wp_t) key(0, wp_k);
    if (play && wp) {
        int w = players[0].pendingweapon == wp_nochange ? players[0].readyweapon : players[0].pendingweapon;
        for (int n = 0; n < 7; n++) { w = (w + wp + 7) % 7; if (players[0].weaponowned[w]) { if (!wp_t) { wp_k = (unsigned char)('1' + w); wp_t = 7; key(1, wp_k); } break; } }
    }
    if (play) {                                                             /* 65536 units = 360 deg, 8 per mouse step */
        static double rest; double st = -yaw * gain * 65536.0 / 360.0 / 8.0 + rest; int n = (int)st; rest = st - n;
        mousex += n;   /* added directly: a second mouse event in one tic would replace the first */
    }
}
int DG_GetKey(int *pressed, unsigned char *k) {
    static uint32_t t; uint32_t n = ms();
    if (n != t) { t = n; static uint32_t f; if (n - f >= 14) { f = n; feed(); } }
    if (kh == kt) return 0;
    *pressed = kq[kh]; *k = kq[kh + 1]; kh = (kh + 2) % 64; return 1;
}
void DG_SetWindowTitle(const char *t) { (void)t; }
int main(int argc, char **argv) { doomgeneric_Create(argc, argv); for (;;) doomgeneric_Tick(); }
