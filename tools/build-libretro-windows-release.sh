#!/bin/sh
# Build the Windows x64 libretro-only release zip locally (MSYS2 UCRT64) and
# print its SHA-256. Attach the resulting zip to the existing GitHub release
# with tools/attach-release-asset.sh (see docs/BETA-PLATFORMS.md).
#
#   ./tools/build-libretro-windows-release.sh
#   -> dist/romsetbor-1.0-beta7-libretro-windows-x64.zip
set -e
export PATH=/ucrt64/bin:/usr/bin:$PATH
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
JOBS=$(nproc 2>/dev/null || echo 4)

# 7 main engines + 43-build full core (both are shipped in the Windows zip).
rm -f romsetbor_libretro.dll romsetbor_full_libretro.dll
make -j"$JOBS" platform=win \
     ENGINES="3711 4153 6330 6330_lns 6391 7555 7735 8025 8025_webm" \
     TARGET_NAME=romsetbor
ENGINES_EXTRA=all make -j"$JOBS" platform=win TARGET_NAME=romsetbor_full

PKG="romsetbor-1.0-beta7-libretro-windows-x64"
rm -rf "dist/$PKG"
mkdir -p "dist/$PKG"
cp romsetbor_libretro.dll romsetbor_libretro.info \
   romsetbor_full_libretro.dll romsetbor_full_libretro.info \
   README.md LICENSE LICENSES.txt CREDITS.md docs/BETA-PLATFORMS.md \
   "dist/$PKG/"
if command -v zip >/dev/null 2>&1; then
    (cd "dist/$PKG" && zip -9 -r "../$PKG.zip" .)
elif command -v python >/dev/null 2>&1; then
    python -m zipfile -c "dist/$PKG.zip" "dist/$PKG"
else
    # Minimal MSYS2 installs may not have zip; Windows bsdtar writes zip with -a.
    (cd dist && tar.exe -a -cf "$PKG.zip" "$PKG")
fi
ls -lh "dist/$PKG.zip"
sha256sum "dist/$PKG.zip"
