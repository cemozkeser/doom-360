# How it works

Everything here is for firmware **v2.0.11.4_build3** and was checked on one ONE RS body in
December 2026. Addresses are run-time physical addresses. For the code and read-only data of the
RTOS image, run-time address = offset in the firmware file + `0x1FCD0`. **Addresses you read out of
code are already run-time addresses; do not add the offset again.**

## The way in

The Ambarella H22 has four Cortex-A53 cores. Three run a ThreadX-based RTOS (screen, camera,
buttons); one runs Linux 4.9. The last Linux start-up script runs `/tmp/SD0/bootup.sh`, a file in
the root of the SD card, as root, about 2.5 to 3 seconds after the kernel starts.

- Linux can read and write RTOS memory through `/dev/mem`. Reading below `0x20000` faults.
- Static 32-bit ARM programs run. The kernel has no 64-bit-time syscalls and logs every attempt.
- If the card has no folder `.sdcard_was_formated` in its root, the camera may format it at start.

## Screen

The LCD channel structure is at `0x16EF4A8`: `+0x00` status, `+0x04` pixel format (31 here),
`+0x20/+0x24` width 256 and height 240, `+0x28/+0x2C` the two display buffers, `+0x40` the GUI's
work buffer. The buffer addresses are heap pointers, so they are read at every start.

- 32-bit pixels, bytes B, G, R, A. Alpha 255 is opaque; the GUI clears to 1, which shows live view.
- The picture is stored rotated: upright pixel (column, row) is at x = 239 - row, y = column.
  x = 240 to 255 is padding.
- Drawing only into the work buffer is not visible, because the GUI redraws it before copying it.
- On the home screen the GUI repaints about once a second, which made live view flicker through.
  This port marks its pixels with alpha 253, looks every millisecond, and repaints at once.

Writing all three buffers takes about 1.3 ms.

## Inputs

| Input | Address | Meaning |
|---|---|---|
| Gyro, newest index | byte `0x198E5A0` | 0 to 2 |
| Gyro sample | `0x198E5A8 + 56 * index` | u32 tick (ms), u32 0, 3 doubles acceleration (g), 3 doubles rotation (rad/s) |
| Touch point | `0x3B5B434` x, `0x3B5B430` y | 0 to 239, stays after release |
| Touch event | `0x340D7EC` | on the touch task's stack: u8 0, `+4` u8 5, `+8` x, `+12` y, `+16` u8 down |
| Button hold counters | u16 `0x198D77E + 6 * n` | 0 when released. n = 1 is RECORD, n = 0 the power button |

Turning is measured around "up", using the accelerometer, so the tilt of the camera does not matter.

## Keeping the camera out of the way

Without this, RECORD starts a recording and swipes open menus. Two stock flags avoid it; each is
read only by the handlers it controls:

| Flag | Normal | While DOOM runs | Effect |
|---|---|---|---|
| byte `0x2F08A20`, "button block" | 0 | 1 | the camera ignores its buttons |
| byte `0x38A2700`, "GUI ready" | 1 | 0 | the camera GUI ignores touches |

The input values above are still updated. DOOM puts both flags back when it ends, and
`bootup.sh` does it if DOOM was killed. Both live in RAM.
