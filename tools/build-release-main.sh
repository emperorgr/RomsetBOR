#!/bin/sh
# RELEASE build: 7 main engines.
set -e
export PATH=/ucrt64/bin:/usr/bin:$PATH
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
JOBS=$(nproc 2>/dev/null || echo 4)
make -j"$JOBS" ENGINES="3711 4153 6330 6330_lns 6391 7555 7735 8025 8025_webm" \
     SDL2_CONFIG="sh $ROOT/tools/sdl2-config-static" \
     standalone 2>&1 | tee logs/build-release-main.log
