# DOOM on the Insta360 ONE RS

Playable DOOM on the camera's own 240×240 touchscreen, at about 65 frames per second.
**You turn by turning the camera.** [Türkçe](README.tr.md)

It runs from the SD card. Nothing is written to the camera's flash: take the card out and
the camera is back to normal.

| Do this | In DOOM |
|---|---|
| Turn the camera left or right | Turn |
| Swipe up and hold | Walk forward (longer swipe: run) |
| Swipe down and hold | Walk back |
| RECORD button | Fire |
| Short tap | Open doors, press switches |
| Quick sideways swipe | Change weapon |
| Power button | Quit DOOM, back to the camera |

There is no sound yet.

## Read this first

- **Only for the ONE RS with firmware v2.0.11.4_build3** (shown as v2.0.11). The program checks
  the firmware code in memory and stops before writing anything if it does not match.
- Tested on **one** camera body, with the 4K Boost lens, for about half an hour in total. Yours may behave differently.
- It writes into the memory of a running camera. That has been harmless here, but it can freeze
  the camera, and nobody can promise it is risk-free. **You do this at your own risk**, and it may
  affect your warranty.
- Never put a modified firmware file on the card. This project does not need one.

## What you need

- An exFAT SD card, and the full serial number of your camera body
- Linux, or Windows with WSL, with `git curl python3 make gcc-arm-linux-gnueabi`

## Build and play

```sh
tools/fetch.sh                                  # doomgeneric and Freedoom
tools/build.sh                                  # makes build/doom
tools/make-card.sh /path/to/card YOUR_SERIAL    # fills the SD card
```

1. Put the card into the camera while it is off. Attach the lens, unplug USB.
2. Wait a minute, then switch the camera on.
3. DOOM starts about 25 to 40 seconds later. Until then, leave the RECORD button alone.

Settings such as turn sensitivity and difficulty are in `doom/doom.conf` on the card. If it does
not start, look at `doom/log.txt`.

**If the camera freezes:** hold the power button until it switches off (or remove the battery),
take the card out, and switch it on again.

## Test without a camera

```sh
tools/build.sh host
python3 tests/sim.py
```

This plays the real game on a simulated camera and checks the controls, the safety stops, and that
nothing outside the screen and two switches is changed.

## How it works

The camera runs two systems at once: an RTOS that owns the screen, and a small Linux on another
core. That Linux runs `bootup.sh` from the SD card as root. DOOM runs there, draws straight into
the RTOS screen buffers, and reads the gyro, touch and buttons from RTOS memory. Details:
[docs/HARDWARE.md](docs/HARDWARE.md).

## Licence and credits

GPL-2.0, see [LICENSE](LICENSE). Built on [doomgeneric](https://github.com/ozkl/doomgeneric) and
id Software's DOOM source. The game data is [Freedoom](https://freedoom.github.io/), under its own
BSD-style licence; neither is stored in this repository. Made by cemozkeser with Claude.

Not affiliated with or endorsed by Insta360, Ambarella, id Software or Bethesda. DOOM is a
trademark of its owner. This repository contains no Insta360 firmware.
