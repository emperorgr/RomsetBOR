#!/bin/sh
# Libretro core: all engines (romsetbor_full_libretro.dll).
set -e
export PATH=/ucrt64/bin:/usr/bin:$PATH
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
JOBS=$(nproc 2>/dev/null || echo 4)
rm -f romsetbor_full_libretro.dll
make -j"$JOBS" platform=win \
     ENGINES_EXTRA=all \
     TARGET_NAME=romsetbor_full 2>&1 | tee logs/build-dll-full.log
