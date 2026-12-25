#!/bin/sh
# Libretro core: 7 main engines (romsetbor_libretro.dll).
set -e
export PATH=/ucrt64/bin:/usr/bin:$PATH
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
JOBS=$(nproc 2>/dev/null || echo 4)
rm -f romsetbor_libretro.dll
make -j"$JOBS" platform=win \
     ENGINES="3711 4153 6330 6330_lns 6391 7555 7735 8025 8025_webm" \
     TARGET_NAME=romsetbor 2>&1 | tee logs/build-dll-main.log
