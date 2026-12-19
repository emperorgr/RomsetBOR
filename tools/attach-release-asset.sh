#!/bin/sh
# Attach a locally built asset to an existing release and merge its SHA-256
# into the release's SHA256SUMS.txt (replacing any entry for the same file).
#
#   ./tools/attach-release-asset.sh <tag> <file> [repo]
#
# Uses gh with the current authenticated account. Never creates a release.
set -eu
if [ "$#" -lt 2 ]; then
    echo "usage: $0 <tag> <file> [repo]" >&2
    exit 1
fi
TAG="$1"
FILE="$2"
REPO="${3:-emperorgr/RomsetBOR}"
[ -f "$FILE" ] || { echo "not a file: $FILE" >&2; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
if gh release download "$TAG" --repo "$REPO" \
     --pattern SHA256SUMS.txt --dir "$TMP" 2>/dev/null; then
    cp "$TMP/SHA256SUMS.txt" "$TMP/SHA256SUMS.new"
else
    : > "$TMP/SHA256SUMS.new"
fi
NAME=$(basename "$FILE")
awk -v name="$NAME" '$2 != name' "$TMP/SHA256SUMS.new" > "$TMP/SHA256SUMS.txt"
(cd "$(dirname "$FILE")" && sha256sum "$NAME") >> "$TMP/SHA256SUMS.txt"
cat "$TMP/SHA256SUMS.txt"
gh release upload "$TAG" "$FILE" "$TMP/SHA256SUMS.txt" \
   --repo "$REPO" --clobber
