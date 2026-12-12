#!/bin/sh
# Build opnheat.exe with Open Watcom v2: wcc386 and wlink on PATH (as open-watcom/setup-watcom
# leaves them), or WATCOM_ENV=path/to/owenv.sh. Output: dist/opnheat.exe
set -e
cd "$(dirname "$0")"
if [ -n "$WATCOM_ENV" ]; then . "$WATCOM_ENV"; fi
# Reproducible: the only thing that differs between two builds with the same compiler is the build
# time wlink writes into the exe's PE header. Set it to SOURCE_DATE_EPOCH (0 if unset).
stamp() {
    pe=$(od -An -tu4 -j60 -N4 "$1" | tr -d ' ')
    [ "$(od -An -c -j"$pe" -N2 "$1" | tr -d ' ')" = PE ] || { echo "$1: not a PE file" >&2; exit 1; }
    t=${SOURCE_DATE_EPOCH:-0}
    printf "$(printf '\\%03o\\%03o\\%03o\\%03o' $((t & 255)) $((t >> 8 & 255)) $((t >> 16 & 255)) $((t >> 24 & 255)))" |
        dd of="$1" bs=1 seek=$((pe + 8)) conv=notrunc 2>/dev/null
}
mkdir -p build dist
for f in opnheat heatlink games setup; do
    wcc386 -bt=nt -bm -5r -ecc -ox -s -we -zq -fo=build/$f.o $f.c
done
wlink system nt_win option quiet name dist/opnheat.exe \
      file build/opnheat.o, build/heatlink.o, build/games.o, build/setup.o
stamp dist/opnheat.exe
ls -l dist/opnheat.exe
