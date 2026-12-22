#!/bin/sh
# Downloads the two things this repository does not contain: doomgeneric (pinned
# commit) and Freedoom (checked against its published SHA-256).
set -e
cd "$(dirname "$0")/.."; mkdir -p build/dl
DG=e257a09527062bfb986b6e5e0780839b6cbd5b71
FD=3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59
if [ ! -d build/doomgeneric ]; then
	git init -q build/doomgeneric
	git -C build/doomgeneric fetch -q --depth 1 https://github.com/ozkl/doomgeneric "$DG"
	git -C build/doomgeneric -c advice.detachedHead=false checkout -q FETCH_HEAD
fi
[ "$(git -C build/doomgeneric rev-parse HEAD)" = "$DG" ] || { echo "wrong doomgeneric commit"; exit 1; }
Z=build/dl/freedoom-0.13.0.zip
[ -f "$Z" ] || curl -fL -o "$Z" https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip
echo "$FD  $Z" | sha256sum -c -
python3 - "$Z" <<'P'
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
for n in ("freedoom1.wad", "COPYING.txt"): open("build/" + ("FREEDOOM-" if n[0] == "C" else "") + n, "wb").write(z.read("freedoom-0.13.0/" + n))
P
echo "ready: now run tools/build.sh"
