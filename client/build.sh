#!/bin/sh
# Static ARMv7 (Cortex-A7, hard-float, musl) build of the device client.
set -e
cd "$(dirname "$0")"
mkdir -p out
zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -Os -static -s \
  -Wall -Wno-unused-result -o out/dash dash.c -lm
file out/dash
ls -l out/dash
