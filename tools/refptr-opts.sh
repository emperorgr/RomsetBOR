#!/bin/sh
# Emit objcopy options that give one engine's .refptr.* COMDAT sections
# unique names. GCC uses these sections for cross-TU data references; when
# several engines are partially linked, identical COMDAT names would merge
# and the later engines would use the first engine's data (or a discarded
# section).
#
# usage: refptr-opts.sh <combined-engine.o> <engine-id>
obj=$1
eng=$2
OBJDUMP=${3:-objdump}
[ -n "$obj" ] && [ -n "$eng" ] || { echo "usage: $0 <object> <engine> [objdump]" >&2; exit 1; }
"$OBJDUMP" -h "$obj" | awk -v e="$eng" '$2 ~ /\.refptr\./ {
    print "--rename-section";
    print $2 "=" $2 "." e;
    print "--redefine-sym";
    print $2 "=" $2 "." e;
}'
