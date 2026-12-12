#!/bin/sh
# Build opnheat.exe with Open Watcom v2: wcc386 and wlink on PATH (as open-watcom/setup-watcom
# leaves them), or WATCOM_ENV=path/to/owenv.sh. Output: dist/opnheat.exe
set -e
cd "$(dirname "$0")"
if [ -n "$WATCOM_ENV" ]; then . "$WATCOM_ENV"; fi
mkdir -p build dist
for f in opnheat heatlink games setup; do
    wcc386 -bt=nt -bm -5r -ecc -ox -s -we -zq -fo=build/$f.o $f.c
done
wlink system nt_win option quiet name dist/opnheat.exe \
      file build/opnheat.o, build/heatlink.o, build/games.o, build/setup.o
ls -l dist/opnheat.exe
