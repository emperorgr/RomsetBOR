#!/bin/sh
# Build the headless smoke-test frontend for Windows.
set -e
export PATH=/ucrt64/bin:/usr/bin:$PATH
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
cc -O2 -static -o test/frontend.exe test/frontend.c \
   -Ideps/libretro-common/include -lm
echo "built test/frontend.exe"
