#!/bin/sh
# Build and run the self-test (a Win32 console program): on Windows (Git Bash), from WSL, or with
# Wine. Pass a real GameSpyMgr.dll (a Windows path) to also patch it in memory, never on disk.
#   ./test.sh [path\to\GameSpyMgr.dll]
set -e
cd "$(dirname "$0")"
if [ -n "$WATCOM_ENV" ]; then . "$WATCOM_ENV"; fi
mkdir -p build
for f in heatlink games heatlink_test; do
    wcc386 -bt=nt -bm -5r -ecc -ox -s -we -zq -fo=build/$f.o $f.c
done
wlink system nt option quiet name build/heatlink_test.exe file build/heatlink_test.o, build/heatlink.o, build/games.o
if command -v wine >/dev/null 2>&1 && [ "$(uname -s)" = Linux ] && ! grep -qi microsoft /proc/version 2>/dev/null; then
    wine build/heatlink_test.exe "$@"
else
    ./build/heatlink_test.exe "$@"
fi
