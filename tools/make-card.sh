#!/bin/sh
# Copies everything to an exFAT SD card. Usage: tools/make-card.sh /path/to/card IRBEN...
set -e
[ -d "$1" ] && [ ${#2} -ge 10 ] || { echo "usage: $0 CARD_FOLDER FULL_BODY_SERIAL"; exit 1; }
cd "$(dirname "$0")/.."; C="$1"
[ -f build/doom ] && [ -f build/freedoom1.wad ] || { echo "run tools/fetch.sh and tools/build.sh first"; exit 1; }
ls "$C" | grep -qiE '^(Insta360.*\.bin|autoexec\.ash)$' && { echo "STOP: firmware or script file in the card root. The camera would flash or run it. Remove it first."; exit 1; }
[ -e "$C/bootup.sh" ] && ! grep -q "DOOM for the Insta360 ONE RS" "$C/bootup.sh" && { echo "STOP: the card already has a different bootup.sh"; exit 1; }
mkdir -p "$C/.sdcard_was_formated" "$C/doom"    # without the first folder the camera may format the card
cp build/doom build/freedoom1.wad "$C/doom/"; cp build/FREEDOOM-COPYING.txt LICENSE "$C/doom/"
[ -f "$C/doom/doom.conf" ] || sed "s/^SERIAL=\"\" /SERIAL=\"$2\" /" card/doom/doom.conf.example > "$C/doom/doom.conf"
cp card/bootup.sh "$C/bootup.sh"; sync
for f in doom freedoom1.wad; do cmp "build/$f" "$C/doom/$f"; done; cmp card/bootup.sh "$C/bootup.sh"
grep '^SERIAL' "$C/doom/doom.conf"; echo "card ready"
