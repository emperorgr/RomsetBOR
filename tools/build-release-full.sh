#!/bin/sh
# RELEASE build: all engines (7 main + every extra), romsetbor_full.exe.
set -e
export PATH=/ucrt64/bin:/usr/bin:$PATH
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
JOBS=$(nproc 2>/dev/null || echo 4)
make -j"$JOBS" ENGINES_EXTRA=all TARGET_NAME=romsetbor_full \
     SDL2_CONFIG="sh $ROOT/tools/sdl2-config-static" \
     standalone 2>&1 | tee logs/build-release-full.log
