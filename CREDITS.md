# Credits

RomsetBOR 1.0 beta 8 is the current public beta release (1.0 beta 5 was skipped) of the Romset Studio
multi-engine OpenBOR host fork, published at
<https://github.com/emperorgr/RomsetBOR>. It would not exist without the
following projects and people.

## OpenBOR

* **OpenBOR Team / Senile Team** — original engine, tools and documentation.
* **DCurrent and the OpenBOR contributors** — upstream engine maintenance and
  the tagged builds RomsetBOR carries:
  <https://github.com/DCurrent/openbor>.
* **Gonzalo Martín Villaescusa** — engine fixes adapted from <https://github.com/gonzalomvp/openbor> (BSD-3-Clause).
* Copyright notices: Roel van Mastbergen & Senile Team (2003), OpenBOR Team
  (2004), and the individual notices kept in each engine source file.

The bundled engines are unmodified upstream builds except for the portability
and compatibility changes listed in `CHANGES.md`. They remain under OpenBOR's
BSD 3-clause licence; the original notice is the first part of `LICENSE`.

## FartsBOR

* **zanac** — FartsBOR, the multi-engine OpenBOR host that RomsetBOR grew from:
  <https://github.com/zanac/FartsBOR>.
* FartsBOR contributed the multi-engine loader, controller and controls-INI
  layer, gameplay helpers, OpenGL/shaders, capture and recording, asset
  extraction, translation hooks and designed-build detection. RomsetBOR keeps
  those features and adds the release/64-bit/compatibility work described in
  `CHANGES.md`.

## AnyBOR

* **retrodiv** - AnyBOR (<https://github.com/retrodiv/AnyBOR-libretro>),
  BSD-3-Clause. RomsetBOR's save-state/rewind and pak-preparation work reuses
  AnyBOR's design ideas and adapted logic: fixed virtual-address engine arena
  with wrapped allocations, snapshotting writable engine sections plus complete
  heap plus live coroutine stack, peak-aware state capacities, engine/build/pak
  identity checks, preserving OS handles across restores, automatic repair of a
  damaged PACK signature only after directory + GIF/PNG anchor validation, and
  engine auto-detection hints (adjacent executable candidates, explicit content
  overrides, bounded executable scanning). RomsetBOR's loose-folder and
  single-game ZIP content support (common/fb_content.c, common/fb_game_path.h)
  and first-run LICENSES.txt placement were likewise designed after AnyBOR's
  content-preparation, cache-key/size-cap and notice-file ideas, implemented
  independently for RomsetBOR's multi-engine layout. See common/fb_savestate.c,
  common/pak_prepare.c, common/detect.c, common/fb_content.c,
  common/fb_game_path.h and common/fb_licenses.c.
  AnyBOR's own glue/port files carried the BSD-3-Clause notice
  "Copyright (c) 2026 retrodiv <retrodiv@proton.me>"; no code was taken from
  engine 3400's separately licensed sources.

## RomsetBOR

* **Romset Studio / RomsetBOR contributors** — RomsetBOR naming and release
  packaging, native x86_64 Windows builds, the PNG `UInt64`/64-bit fix,
  SPAK reader, pak-offset shim, 64-bit PAK32 support, per-game compatibility
  profiles, gameplay test, libretro core packaging, save states/rewind, pak
  signature repair/transforms and this documentation.

RomsetBOR is an independent project. It is not affiliated with or endorsed by
the OpenBOR Team, Senile Team or the FartsBOR author. "Romset Studio" keeps its
own version 1.0.0; the **1.0 beta 8** label applies to RomsetBOR only.

## Third-party libraries linked into the release

These are the libraries actually compiled or linked into the shipped Windows
x64 executables and libretro cores. Their full licence texts are in the
corresponding `deps/` directories in the source tree.

| Library | Version | Licence | Used for |
|---|---|---|---|
| SDL2 | 2.30.9 | zlib licence | Window, OpenGL context, audio, keyboard, game controllers, threads (static link) |
| libpng | 1.6.43 | libpng License v2 | PNG decoding in the engines and the host |
| zlib | 1.3.1 | zlib licence | Deflate/zlib streams in paks, PNG and engine data |
| libogg | bundled Xiph source | BSD 3-clause (Xiph.Org) | Ogg container parsing |
| libvorbis / libvorbisfile | bundled Xiph source | BSD 3-clause (Xiph.Org) | Ogg Vorbis music and sound decoding |
| libvpx (VP8 decoder) | 1.15.2 | BSD 3-clause (WebM Project) | WebM video playback in engine 8025_webm |
| libretro-common / libco | bundled RetroArch source | MIT (`libretro.h`, `retro_*.h`, `boolean.h`) and public domain / ISC (`libco`) | Libretro ABI and cooperative threading |
| stb_image / stb_image_write | 2.34 / 1.19 | Public domain (Sean Barrett) | Host image loading and PNG writing |
| MinGW-w64 runtime / winpthreads | MSYS2 UCRT64 | MinGW-w64 / public-domain-style permissive terms | Static C runtime and threading support |

The release also uses the Windows system libraries linked by SDL2 and MinGW
(kernel32, user32, gdi32, winmm, imm32, ole32, oleaut32, version, uuid,
advapi32, setupapi, shell32, dinput8, opengl32, psapi) and WinHTTP (`winhttp`)
for the self-update check/download. The bundled zlib provides zip inflate for
the self-update staging and the SHA-256 implementation is built into the host.

## Bundled shaders

The `shaders/` directory contains curated presets from
[libretro/glsl-shaders](https://github.com/libretro/glsl-shaders). Each file
keeps its original copyright and licence header; `shaders/LICENSES.md` records
the upstream path and licence family. `scanlines-simple` is the original
public-domain FartsBOR/RomsetBOR shader.

## Optional external tools (not linked, not shipped in the release zip)

* **FFmpeg** — used for video recording/auto-clip when the user supplies
  `ffmpeg.exe`. Licence depends on the build (LGPL 2.1+ or GPL); RomsetBOR
  does not redistribute it in the release zip.
* **ffprobe/ffplay** — optional companions for inspecting and playing captured
  media.

## Game content

No game data, pak, artwork or music is included in RomsetBOR. Games remain the
property of their authors; RomsetBOR only reads them.
