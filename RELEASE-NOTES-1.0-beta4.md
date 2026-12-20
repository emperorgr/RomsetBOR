# RomsetBOR 1.0 beta 4 - release notes

**Release label:** RomsetBOR 1.0 beta 4  
**Tag / semver:** `v1.0-beta4` / `1.0.0-beta.4`  
(The Romset Studio application keeps its own 1.0.0 version; each bundled
OpenBOR engine keeps its upstream build number.)

**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 4 is the fourth public beta of the multi-engine OpenBOR
host fork of FartsBOR/OpenBOR, made for Romset Studio but usable standalone.
This release adds loose-folder and single-game ZIP support, the embedded
`LICENSES.txt` / `--licenses` notice, the reviewed save-state memory-sizing
decision, and new BETA platforms with libretro cores.

## Downloads

| Asset | Platform | Status / contents |
|---|---|---|
| `RomsetBOR-1.0-beta4-win64.zip` | Windows x64 | **Supported** standalone: `romsetbor.exe` (7 main engines), `romsetbor_full.exe` (43 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-1.0-beta4-linux-x64.tar.gz` | Linux x64 | **BETA, untested**: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta4-linux-arm64.tar.gz` | Linux ARM64 (Raspberry Pi 64-bit / ARM64 handhelds) | **BETA, untested**: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta4-macos-arm64.zip` | macOS Apple Silicon | **BETA, untested**, unsigned: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta4-macos-x64.zip` | macOS Intel | **BETA, untested**, unsigned, best-effort: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta4-libretro-linux-x64.zip` | RetroArch Linux x64 | **BETA, untested**: `romsetbor_libretro.so` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta4-libretro-linux-arm64.zip` | RetroArch Linux ARM64 | **BETA, untested**: `romsetbor_libretro.so` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta4-libretro-macos-arm64.zip` | RetroArch macOS Apple Silicon | **BETA, untested**: `romsetbor_libretro.dylib` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta4-libretro-macos-x64.zip` | RetroArch macOS Intel | **BETA, untested**, best-effort: `romsetbor_libretro.dylib` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta4-libretro-android-arm64.zip` | RetroArch Android arm64 (Android 8.0+) | **BETA, untested**, best-effort: `romsetbor_libretro_android.so` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta4-libretro-windows-x64.zip` | RetroArch Windows x64 | **BETA, untested**: `romsetbor_libretro.dll` + `romsetbor_full_libretro.dll` and their `.info` files; built locally and attached by hand (the same DLLs are also in `RomsetBOR-1.0-beta4-win64.zip`) |

All new platforms and libretro packages are **BETA and untested** by the
release maintainer; **Windows x64 standalone remains the primary tested
release**. Detailed install notes, Raspberry Pi / Linux handheld / RetroArch /
Android instructions and limitations are in
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

Download `SHA256SUMS.txt` from the release and verify every downloaded asset.
Linux, macOS, libretro and Android packages are built by GitHub Actions from
the release tag; the Windows standalone and Windows libretro zips are built
locally and cover every asset in the release checksum file.

## What's new in 1.0 beta 4

### Loose-folder and ZIP games

* **Unpacked game folders**: a folder containing `data/models.txt` (or the
  `data` folder itself) is accepted wherever a `.pak` is accepted, in the
  standalone program and libretro cores, for the 7 main engines and the
  43-build full executable/core. Loose-file lookups resolve against the game
  root without changing the process directory; the game folder stays strictly
  read-only, and settings, saves, logs, prepared pak copies, ZIP cache and save
  states stay under the normal writable save directory.
* **Single-game ZIPs**: a `.zip` containing one `.pak`/`.spk` (optionally in a
  wrapper folder) or one `data/` tree works as content. Stored and
  raw-deflated entries are extracted into a hash-keyed cache under
  `<save dir>/OpenBOR/zipcache/`, never next to the archive. The ZIP reader
  validates central directories, CRCs, sizes and paths, rejects traversal /
  absolute / device / duplicate / symlink entries, encrypted or ZIP64
  archives and unsupported methods, and enforces entry/size/ratio limits with
  stale-partial and oldest-cache cleanup.
* **Detection and libretro**: folder and ZIP content work with
  `--detect-build`, `--detect-build-batch`, `--list-characters` and
  `--extract-assets`; file-name build tags and adjacent executable build tags
  are handled; libretro `.info` files advertise `pak|zip`.

### LICENSES.txt and `--licenses`

* Added repository-root `LICENSES.txt` combining the OpenBOR / FartsBOR /
  RomsetBOR BSD-3-Clause notice, credits and project notices, AnyBOR's own
  BSD-3-Clause notice, bundled dependency licences and bundled shader notices.
* The notice text is embedded in all executables and libretro cores; the new
  `--licenses` option prints the exact embedded text and exits.
* On first run (or when missing/outdated) RomsetBOR writes
  `<save dir>/LICENSES.txt` atomically; an identical existing file is left
  untouched. This applies to standalone and libretro paths.

### Memory-sizing decision

Save-state snapshots size themselves to the current engine arena heap length
(no fixed peak-derived capacity), and rewind uses dynamic page-shared
snapshots capped at 192 MiB. A learned per-game peak-heap cache was reviewed
and deliberately skipped: it would not reduce memory use or save-state size
without changing heap/restore semantics, and would only add a writable
side-file. Existing `.pak` save states remain compatible; folder/ZIP content
uses a deterministic 64-bit content hash. See the note in
[docs/savestates.md](docs/savestates.md).

### New platforms (all BETA, untested)

* **Linux ARM64 standalone**: `romsetbor-1.0-beta4-linux-arm64.tar.gz` for
  64-bit Raspberry Pi OS / Ubuntu ARM64 / ARM64 handhelds, built by CI
  (best-effort).
* **Libretro cores**: Linux x64, Linux ARM64, macOS arm64, macOS x64,
  Android arm64 (Android 8.0+ / API 26, best-effort) and Windows x64 (main +
  43-engine full DLLs); all BETA and untested on the new platforms.
* Full notes and limitations: [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

### Version, updater, builds and tests

* Version label updated to **1.0 beta 4** in the standalone binaries,
  embedded licence text, libretro metadata and docs; tag `v1.0-beta4`
  (semver `1.0.0-beta.4`). The self-updater parses `1.0 beta 4`,
  `v1.0-beta4` and `1.0.0-beta.4` equivalently, sees beta 4 as equal to its
  own tag, and ranks beta 4 newer than beta 3.
* Rebuilt all 7 main + 36 extra engines (43 builds), both standalone
  executables, both libretro DLLs and `romsetbor-updater.exe` with zero
  warnings; smoke-tested a folder game, a ZIP game and a `.pak` game with
  save/load.

## Install and run

* **Windows x64**: unzip `RomsetBOR-1.0-beta4-win64.zip` and run
  `romsetbor.exe "Game.pak"` (or a game folder / single-game `.zip`, or
  `romsetbor_full.exe` for all 43 builds). Keep the executables, DLLs/INFO
  files, `romsetbor-updater.exe`, shaders and `gamecontrollerdb.txt` together.
* **Linux x64/ARM64 (BETA, untested)**: install runtime SDL2 and OpenGL
  (`sudo apt-get install libsdl2-2.0-0 libgl1 libgl1-mesa-dri` on
  Debian/Ubuntu), extract the tarball, `chmod +x romsetbor` and run
  `./romsetbor "Game.pak"` (or a folder / `.zip`).
* **macOS arm64/x64 (BETA, untested, unsigned)**: `brew install sdl2`, unzip
  the archive for your CPU, then clear quarantine with
  `xattr -dr com.apple.quarantine ./romsetbor` or right-click -> **Open**.
  Run `./romsetbor "Game.pak"`.
* **RetroArch (BETA, untested)**: copy the matching core and
  `romsetbor_libretro.info` into RetroArch's `cores/` directory (keep the
  `_android.so` suffix on Android); see
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

More detail, the full flag table and build instructions are in
[README.md](README.md), [docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md)
and [CHANGES.md](CHANGES.md). Tested games are listed in
[docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).

## Feedback

Report issues at <https://github.com/emperorgr/RomsetBOR/issues>. Include the
version (**RomsetBOR 1.0 beta 4**), platform, engine build if known, game name
and steps to reproduce. Do not upload copyrighted game paks.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). Save states/rewind and
pak preparation follow ideas from **AnyBOR** (retrodiv, BSD-3-Clause).
Loose-folder/ZIP content support and `LICENSES.txt` placement were likewise
designed after AnyBOR's content-preparation, cache-key/size-cap and
notice-file ideas. The OpenBOR BSD 3-clause licence and original notices are
kept in [LICENSE](LICENSE); full attribution and third-party library licences
are in [CREDITS.md](CREDITS.md) and [LICENSES.txt](LICENSES.txt). The complete
dated history is in [CHANGES.md](CHANGES.md).
