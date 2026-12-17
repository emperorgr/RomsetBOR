#!/bin/sh
# test/boot_test.sh <core.so> <engine> <game.pak> <workdir> [frames]
#
# Boot test of one engine with one mod: the pak is linked as
# "<name> [ob<engine>].pak" (the engine is forced by the file name tag), run
# for <frames> frames (default 4000) with START pressed every 300 frames, then
# unloaded. Prints one line:
#   <engine> <pak> started=<0|1> models=<0|1> level=<0|1> error=<0|1> unload=<0|1>
# started: the core started that engine; models: "Loading models ... Done";
# level: a level was loaded (its data released at the end); error: the engine
# shut down with an error; unload: the frontend unloaded the game cleanly.
set -e
CORE=$1; ENG=$2; PAK=$3; W=$4; FR=${5:-4000}
HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$W"; mkdir -p "$W"
NAME=$(basename "$PAK" .pak | sed 's/ *\[ob[0-9a-z_]*\]//')
ln -s "$(readlink -f "$PAK")" "$W/$NAME [ob$ENG].pak"
K=""; f=300; while [ $f -lt $((FR - 300)) ]; do K="$K $f:0:START"; f=$((f + 300)); done
set +e
timeout 1200 "$HERE/frontend" "$CORE" "$W/$NAME [ob$ENG].pak" "$W/r" "$FR" $K > "$W/frontend.log" 2>&1
set -e
LOG=$(find "$W/r" -name OpenBorLog.txt 2>/dev/null | head -1)
g() { grep -q "$1" "$2" 2>/dev/null && echo 1 || echo 0; }
started=$(g "Starting engine $ENG " "$W/frontend.log")
models=$( [ -n "$LOG" ] && g "Loading models.*Done" "$LOG" || echo 0)
level=$( [ -n "$LOG" ] && g "Release level data" "$LOG" || echo 0)
error=$(grep -qi "could not load the game\|Error\b.*shutdown\|^\*\*\*\*\* Error\|Fatal" "$W/frontend.log" "$LOG" 2>/dev/null && echo 1 || echo 0)
unload=$(g "unload ok" "$W/frontend.log")
echo "$ENG $(basename "$PAK" | tr ' ' '_') started=$started models=$models level=$level error=$error unload=$unload"
