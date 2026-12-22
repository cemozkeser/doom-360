#!/bin/sh
# DOOM for the Insta360 ONE RS. The camera's own Linux runs this file from the SD
# card as root, about 3 seconds after power-on. Nothing here writes to flash:
# take the card out and the camera is back to normal.
SD="${SD:-/tmp/SD0}"
MTD8="${MTD8:-/dev/mtdblock8}"	# camera settings, only read, to check the serial number
TMP="${TMP:-/tmp}"
D="$SD/doom"
SERIAL="" DELAY=20 PLAY_SECONDS=0 GAIN=2.5 SKILL=2 MAP="1 1" WAD=freedoom1.wad
[ -f "$D/doom.conf" ] || exit 0
tr -d '\r' < "$D/doom.conf" > "$TMP/doom.conf" && . "$TMP/doom.conf"

GB=$((0x2F08A20))	# camera "button block" byte, normally 0
GT=$((0x38A2700))	# camera "GUI ready" byte, normally 1
LOG="$TMP/doom.log"

finish() {
	[ -f "$D/log.txt" ] && mv "$D/log.txt" "$D/log.old.txt"
	cp "$LOG" "$D/log.txt"
	sync
}
run() {
	echo "oners-doom" > "$LOG"
	if [ ${#SERIAL} -lt 10 ]; then echo "STOP: set SERIAL in doom/doom.conf first" >> "$LOG"; finish; return; fi
	if ! tr '\0' '\n' < "$MTD8" | grep -qF "$SERIAL"; then echo "STOP: this camera does not have serial $SERIAL" >> "$LOG"; finish; return; fi
	mkdir -p "$TMP/doomrun" && cp "$D/doom" "$TMP/doomrun/doom" && chmod 755 "$TMP/doomrun/doom" && cd "$TMP/doomrun" || return
	sleep "$DELAY"
	b=$(devmem $GB 8); t=$(devmem $GT 8)
	DOOM_SECONDS="$PLAY_SECONDS" DOOM_GAIN="$GAIN" ./doom -iwad "$D/$WAD" -mb 16 -skill "$SKILL" -warp $MAP >> "$LOG" 2>&1
	echo "exit=$?" >> "$LOG"
	# Safety net: if DOOM died while the camera's own inputs were switched off, switch them on again.
	if grep -q "gates: closed" "$LOG"; then
		if [ "$b" = "0x00" ] && [ "$(devmem $GB 8)" = "0x01" ]; then devmem $GB 8 0; echo "launcher reopened buttons" >> "$LOG"; fi
		if [ "$t" = "0x01" ] && [ "$(devmem $GT 8)" = "0x00" ]; then devmem $GT 8 1; echo "launcher reopened touch" >> "$LOG"; fi
	fi
	finish
}
run </dev/null >/dev/null 2>&1 &
exit 0
