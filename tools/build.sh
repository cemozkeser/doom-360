#!/bin/sh
# Builds build/doom for the camera, or build/doom-host for the simulator with "host".
# Needs: arm-linux-gnueabi-gcc (Debian/Ubuntu: gcc-arm-linux-gnueabi), or cc for "host".
set -e
cd "$(dirname "$0")/.."; SRC=build/doomgeneric/doomgeneric
[ -d "$SRC" ] || { echo "run tools/fetch.sh first"; exit 1; }
if [ "$1" = host ]; then CC="${CC:-cc}" ARCH="" LD="" OUT=build/doom-host O=build/obj-host
else CC="${CC:-arm-linux-gnueabi-gcc}" ARCH="-march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=softfp -mtune=cortex-a53" LD=-static OUT=build/doom O=build/obj-arm; fi
mkdir -p "$O"
FLAGS="-std=gnu11 -O2 -pthread -fcommon -w -DNORMALUNIX -DLINUX -D_DEFAULT_SOURCE -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -I$SRC -Isrc $ARCH"
OBJS=$(sed -n 's/^SRC_DOOM = //p' "$SRC/Makefile" | tr -d '\r' | sed 's/doomgeneric_xlib\.o//')
for o in $OBJS; do echo "${o%.o}"; done | xargs -P "$(nproc)" -I{} $CC $FLAGS -c "$SRC/{}.c" -o "$O/{}.o"
$CC $FLAGS -c src/doomgeneric_oners.c -o "$O/doomgeneric_oners.o"
( cd "$O" && $CC $ARCH $LD -s -o "../${OUT#build/}" $OBJS doomgeneric_oners.o -lm -pthread )
ls -l "$OUT"
