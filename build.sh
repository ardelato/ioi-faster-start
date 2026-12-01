#!/bin/sh
# Builds both DLLs into dist/. Needs zig (https://ziglang.org), which cross-compiles for Windows from
# any system. With Python: pip install ziglang, then ZIG="python -m ziglang" ./build.sh
set -eu
ZIG=${ZIG:-zig}
mkdir -p dist
# shellcheck disable=SC2086  # ZIG may be several words
$ZIG cc -target x86_64-windows-gnu -shared -O2 -Wall -o dist/X3DAudio1_7.dll src/loader.c src/loader.def
# shellcheck disable=SC2086
$ZIG cc -target x86_64-windows-gnu -shared -O2 -Wall -o dist/ioi_faster_start.dll src/faster_start.c
rm -f dist/*.lib dist/*.pdb
cp ioi_faster_start.ini dist/
ls -l dist
