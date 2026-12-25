#!/bin/sh
# Static ARMv7 (Cortex-A7, hard-float, musl) build of the device client.
set -e
cd "$(dirname "$0")"
mkdir -p out
T="-target arm-linux-musleabihf -mcpu=cortex_a7"
zig cc $T -O3 -ffast-math -Wall -c -o out/space3d.o space3d.c  # the 3D scene: speed over size
zig cc $T -O3 -ffast-math -Wall -c -o out/viz.o viz.c
zig cc $T -O3 -ffast-math -Wall -c -o out/glow.o glow.c
zig cc $T -O2 -Wall -c -o out/orbit.o orbit.c
zig cc $T -O2 -Wall -c -o out/moon.o moon.c
zig cc $T -Os -static -s \
  -Wall -Wno-unused-result -o out/dash dash.c out/space3d.o out/viz.o out/glow.o out/orbit.o out/moon.o -lm
file out/dash
ls -l out/dash
