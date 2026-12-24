# RomsetBOR 1.0 beta 7 - release notes

**Release label:** RomsetBOR 1.0 beta 7  
**Tag / semver:** `v1.0-beta7` / `1.0.0-beta.7`  
**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 7 is a public beta of the multi-engine OpenBOR host fork of
FartsBOR/OpenBOR, made for Romset Studio but usable standalone. It is mainly
about faster loading of big games and fixing crashes.

## Downloads

| Asset | Platform | Status / contents |
|---|---|---|
| `RomsetBOR-1.0-beta7-win64.zip` | Windows x64 | **Supported** standalone: `romsetbor.exe` (7 main engines), `romsetbor_full.exe` (43 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-windows-x86_64.zip` | Windows x64 | The same file as the win64 zip, under the name the updater looks for first |
| `romsetbor-1.0-beta7-libretro-windows-x64.zip` | RetroArch Windows x64 | **BETA**: `romsetbor_libretro.dll` + `romsetbor_full_libretro.dll` and their `.info` files |
| `romsetbor-1.0-beta7-linux-x64.tar.gz` | Linux x64 | **BETA**: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta7-linux-arm64.tar.gz` | Linux ARM64 | **BETA, untested** |
| `romsetbor-1.0-beta7-macos-x64.zip` | macOS Intel | **BETA, untested**, unsigned, best-effort |
| macOS Apple Silicon (arm64) | macOS arm64 | **Coming soon** (not in this release) |
| `romsetbor-1.0-beta7-libretro-linux-x64.zip` | RetroArch Linux x64 | **BETA** |
| `romsetbor-1.0-beta7-libretro-linux-arm64.zip` | RetroArch Linux ARM64 | **BETA, untested** |
| `romsetbor-1.0-beta7-libretro-macos-x64.zip` | RetroArch macOS Intel | **BETA, untested**, best-effort |
| `romsetbor-1.0-beta7-libretro-android-arm64.zip` | RetroArch Android arm64 (Android 8.0+) | **BETA, untested**, best-effort |

The Linux, macOS and Android packages are built by GitHub Actions from the
release tag and appear on the release when that build finishes. Download
`SHA256SUMS.txt` from the release and check the files you download.

## What's new in 1.0 beta 7

### Faster and more stable

* **Big games load faster.** Finding sprites by name, preparing them and
  handing out memory all take much less work. Pictures look the same.
* **Fixed a crash at start when the save folder path is long** (engine builds
  4432 to 6212, right after "Game Selected").
* **Fixed several other crashes and freezes** caused by games asking for
  values that do not exist: numbers from scripts, models and levels that are
  out of range, unknown character names in selection lists, very long weapon
  lists, and freeing 65535 or more sprites in engine 3711. Builds 7530, 7555
  and 7735 accept `@script` before the first animation.
* **Small engine fixes**: points from player 2's projectiles go to player 2,
  characters are less likely to get stuck at the screen edges, and draw order
  and mirror reflections are more reliable. Some of these are adapted from
  Gonzalo Martín Villaescusa's <https://github.com/gonzalomvp/openbor> (BSD-3).

### Games

* **Battle Arena Toshinden Origin** no longer stops with "Error loading level
  list": lines in `data/video.txt` that name files the game does not have are
  ignored and written to the log.
* **8025 / 8025_webm** now know the script functions `translate`,
  `loadtranslation` and `loadfont`, which Open Galaxy uses.

### Game info and testing

* Reviewed (hand-corrected) move names survive `--extract-info`.
* A renamed data folder is noticed and the game is extracted again.
* Game info files containing a tab or line break can be read back.
* JSON files written by RomsetBOR are always valid UTF-8, even when a game's
  file names are not.
* The gameplay test / auto-capture gets past more places where it stalled
  (pause menu, cutscenes, training-only modes) and no longer counts a dummy
  that cannot move or attack as a fight. New option `--explore-extra-seconds`.

### Updater

* The updater never downloads a libretro zip or another platform's zip in
  place of the Windows program.

## Limits to know

* **The Windows files of this release were built on Linux and tested only
  under Wine, not on real Windows.**
* Save states made with beta 6 or older will not load: a state loads only
  with the same build and engine. In-game saves and high scores are kept.
* In the libretro cores, save states are Windows x64 and Linux x64 only, and
  there is no rewind, run-ahead or netplay.
* A game that loads is not promised to be playable to the end. The list in
  [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md) was made with earlier builds.

## Install and run

* **Windows x64**: unzip `RomsetBOR-1.0-beta7-win64.zip` and run
  `romsetbor.exe "Game.pak"` (or `romsetbor_full.exe` for all 43 builds).
  Keep all the files together.
* **Linux, macOS, RetroArch**: see
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

## Feedback

Report issues at <https://github.com/emperorgr/RomsetBOR/issues>. Include the
version (**RomsetBOR 1.0 beta 7**), platform, engine build if known, game name
and steps to reproduce. Do not upload copyrighted game paks.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). Full credits are in
[CREDITS.md](CREDITS.md), licences in [LICENSE](LICENSE) and
[LICENSES.txt](LICENSES.txt), and the dated history in
[CHANGES.md](CHANGES.md).
