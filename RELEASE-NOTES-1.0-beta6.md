# RomsetBOR 1.0 beta 6 - release notes

**Release label:** RomsetBOR 1.0 beta 6  
**Tag / semver:** `v1.0-beta6` / `1.0.0-beta.6`  
(The Romset Studio application keeps its own 1.0.0 version; each bundled
OpenBOR engine keeps its upstream build number. 1.0 beta 5 was skipped.)

**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 6 is the next public beta of the multi-engine OpenBOR
host fork of FartsBOR/OpenBOR, made for Romset Studio but usable standalone.
It adds per-game save-state slots, save states on every build, during WebM
videos and in RetroArch, known games by content, gamepad shortcuts,
fast-forward, the Move list page, real gameplay capture, faster starts of
big paks, paks over 2 GB and names with special characters.

## Downloads

| Asset | Platform | Status / contents |
|---|---|---|
| `RomsetBOR-1.0-beta6-win64.zip` | Windows x64 | **Supported** standalone: `romsetbor.exe` (7 main engines), `romsetbor_full.exe` (43 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-1.0-beta6-linux-x64.tar.gz` | Linux x64 | **BETA, untested**: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta6-linux-arm64.tar.gz` | Linux ARM64 (Raspberry Pi 64-bit / ARM64 handhelds) | **BETA, untested**: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta6-macos-arm64.zip` | macOS Apple Silicon | **BETA, untested**, unsigned: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta6-macos-x64.zip` | macOS Intel | **BETA, untested**, unsigned, best-effort: `romsetbor` standalone (7 main engines), docs, shaders |
| `romsetbor-1.0-beta6-libretro-linux-x64.zip` | RetroArch Linux x64 | **BETA**: `romsetbor_libretro.so` + `romsetbor_libretro.info` (7 main engines); real RetroArch save states tested on Linux x64 only |
| `romsetbor-1.0-beta6-libretro-linux-arm64.zip` | RetroArch Linux ARM64 | **BETA, untested**: `romsetbor_libretro.so` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta6-libretro-macos-arm64.zip` | RetroArch macOS Apple Silicon | **BETA, untested**: `romsetbor_libretro.dylib` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta6-libretro-macos-x64.zip` | RetroArch macOS Intel | **BETA, untested**, best-effort: `romsetbor_libretro.dylib` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta6-libretro-android-arm64.zip` | RetroArch Android arm64 (Android 8.0+) | **BETA, untested**, best-effort: `romsetbor_libretro_android.so` + `romsetbor_libretro.info` (7 main engines) |
| `romsetbor-1.0-beta6-libretro-windows-x64.zip` | RetroArch Windows x64 | **BETA**: `romsetbor_libretro.dll` + `romsetbor_full_libretro.dll` and their `.info` files; built locally and attached by hand (the same DLLs are also in `RomsetBOR-1.0-beta6-win64.zip`) |

Windows x64 standalone remains the primary tested release. Other platforms
are BETA; detailed install notes and limitations are in
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

Download `SHA256SUMS.txt` from the release and verify every downloaded asset.
Linux, macOS, libretro and Android packages are built by GitHub Actions from
the release tag; the Windows standalone and Windows libretro zips are built
locally and cover every asset in the release checksum file.

## What's new in 1.0 beta 6

### Save states

* **Save states no longer overwrite each other between games.** Every game now
  has its own ten save-state slots, stored in `Saves/states/<name>-<key>/`
  under the active engine's save folder. In the standalone program a `.pak` is
  keyed by its content, so a renamed or moved `.pak` keeps its slots; unpacked
  folders and ZIP games are keyed by their path instead (a moved folder starts
  with empty slots). A state still loads only with the same build, engine and
  save folder, and changes the save folder (`--save-dir`) are a separate set
  of slots. Save states from older versions do not load; in-game saves and
  high scores are kept.
* **Save states on all 43 engines.** `romsetbor_full.exe` now saves, loads and
  rewinds on all 43 OpenBOR builds (the 7 main engines and the other 36 extra
  builds); `romsetbor_full_libretro` saves and loads on all 43 (RetroArch has
  no rewind). They use the same slots, files and safety checks as the main
  engines. Trophies, cheats and the other main-build extras are not added to
  the extra engines.
* **Save states during WebM videos** on `8025_webm` (standalone and libretro).
  Saving stops the video decoders and records each video's file, position,
  volume and repeat setting; loading restarts the video at that position.
  Picture and sound resume from the nearest earlier key frame, so a short jump
  or pause is possible. Rewind history is not recorded while a looping video
  plays. A video without a seek index is read from the start and frames
  before the saved position are skipped.
* **Save states in the libretro cores (RetroArch)** on Windows x64 and Linux
  x64 only: all 7 engines in the standard core and all 43 in the full core.
  Put the core in RetroArch's `cores/` folder and the new `.info` file in
  RetroArch's `info/` folder; with an old `.info`, RetroArch does not offer save
  states. In RetroArch a state is tied to the same core build, engine, game
  file path and save folder (moving or renaming the game or save folder makes
  the core refuse it), and survives closing and reopening RetroArch. **No rewind, run-ahead or netplay** in RetroArch (and
  no frontend cheats). Real RetroArch was tested on Linux x64 only; the
  Windows x64 cores were tested with the supplied libretro test host — please
  report problems with your RetroArch version and platform.
* **The save-state question** (standalone F1 option, and
  `openbor_prefer_save_states` in the core) now only matters if the engine
  about to be used cannot save states. All 43 builds support save states
  today, so the question normally does not appear.

### Finding and starting games

* **Known games are recognised even when renamed.** A `.pak` that was already
  tested is recognised by its content (size and directory table, never the
  name) and starts with the tested engine. An explicit engine choice still
  wins. `--no-known-games` / `known_games=off` switches the table off;
  `known_games.txt` adds or overrides entries.
* **Faster start of big paks.** A recognised large pak whose engine is known
  (for example Final Fight LNS V04.3) starts without re-reading and
  re-analysing the whole archive; the measured startup wait is about a
  quarter of the previous one.
* **Paks over 2 GB.** File metadata and PAK32 offsets use 64-bit values, so
  large paks are found and addressed correctly.
* **Names with special characters.** Paks, unpacked folders, single-game ZIPs
  and save-state folders with Unicode, accented or symbol characters work in
  the standalone program (including non-English game names).

### Playing, controls and capture

* **Gamepad shortcuts with the default table.** Every function key can be
  used from a gamepad by holding Back and pressing another button: Back+X
  menu, Back+RB save state, Back+LB load state (hold), Back+D-pad Right next
  slot, Back+RT fast-forward, Back+LT rewind, Back+Start quit (hold), plus
  input strip, shader next/toggle, fullscreen, screenshot and record. The F1
  menu can be driven with a pad; shortcuts can be changed in F1 > Gamepad
  shortcuts or with `pad_*` keys in `romsetbor.ini`. Back alone still reaches
  the game as a short press. See
  [docs/gamepad-shortcuts.md](docs/gamepad-shortcuts.md).
* **Fast-forward.** Hold Tab (or the pad shortcut) for 2x/4x/8x speed with an
  on-screen indicator; `--fast-forward-speed` sets the multiplier and
  `--fast-forward-toggle` makes it a toggle. Fast-forward is off in capture,
  recording, gameplay-test, attract, replay and netplay modes unless allowed.
* **Move list.** The F1 menu has a scrollable Move list page built from the
  game's extracted info (`--extract-info` / gameinfo files), and macros can
  show the move name from the same info.
* **Real gameplay capture.** `--auto-capture` and `--auto-clip-gameplay` use
  strict real-fight detection (playable level, visible HUD and live visible
  enemies, player response to input) and auto-play; `capture.json` records the
  reason. Capture-only invincibility keeps the game alive without writing game
  saves.

### Version and updater

* Version label updated to **1.0 beta 6** in the standalone binaries, embedded
  licence text, libretro metadata and docs; future tag `v1.0-beta6`
  (semver `1.0.0-beta.6`). The self-updater sees beta 6 as newer than beta 4
  and treats its own tag as equal.
* All Windows targets were rebuilt with zero warnings. Tested games and
  existing features are listed in [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md)
  and the release test report.

## Limits to know

* Save states from older versions **do not load** (a state loads only with the
  same build and engine; standalone `.pak` slots follow pak content, while
  unpacked folders and ZIP games use their path; RetroArch also requires the
  same game path and save folder). In-game saves and high scores are kept.
* In the libretro cores, save states are Windows x64 and Linux x64 only; on
  macOS, ARM and Android the core reports no save states. Rewind, run-ahead
  and netplay are not supported in RetroArch, and frontend cheats are not
  supported.
* `8025_webm` rewind history is not recorded while a looping video plays;
  loading during video resumes from the nearest earlier key frame.
* The known-game table never hides saved games, high scores or save states
  made under another engine.
* Gamepad shortcut defaults apply to known pads; an unknown joystick uses
  numbered button defaults that can be changed in F1 > Gamepad shortcuts.

## Install and run

* **Windows x64**: unzip `RomsetBOR-1.0-beta6-win64.zip` and run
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
* **RetroArch (BETA)**: put the matching core in RetroArch's `cores/` folder
  and its `romsetbor_libretro.info` in RetroArch's `info/` folder (keep the
  `_android.so` suffix on Android); see
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

More detail, the full flag table and build instructions are in
[README.md](README.md), [docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md)
and [CHANGES.md](CHANGES.md). Tested games are listed in
[docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).

## Feedback

Report issues at <https://github.com/emperorgr/RomsetBOR/issues>. Include the
version (**RomsetBOR 1.0 beta 6**), platform, engine build if known, game name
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
