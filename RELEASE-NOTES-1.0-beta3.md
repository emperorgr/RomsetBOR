# RomsetBOR 1.0 beta 3 - release notes

**Release label:** RomsetBOR 1.0 beta 3  
**Tag / semver:** `v1.0-beta3` / `1.0.0-beta.3`  
(The Romset Studio application keeps its own 1.0.0 version; each bundled
OpenBOR engine keeps its upstream build number.)

**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 3 is the third public beta of the multi-engine OpenBOR
host fork of FartsBOR/OpenBOR, made for Romset Studio but usable standalone.
This release focuses on stuck-game compatibility, engine 3711 limits, move
macros, capture reliability, and save states/rewind/pak preparation.

## Downloads

| Asset | Platform | Contents |
|---|---|---|
| `RomsetBOR-1.0-beta3-win64.zip` | Windows x64 (supported) | `romsetbor.exe` (7 main engines), `romsetbor_full.exe` (43 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-1.0-beta3-linux-x64.tar.gz` | Linux x64 (**BETA**) | `romsetbor` standalone with the 7 main engines plus docs/shaders |
| `romsetbor-1.0-beta3-macos-arm64.zip` | macOS Apple Silicon (**BETA**, untested) | `romsetbor` standalone with the 7 main engines plus docs/shaders |
| `romsetbor-1.0-beta3-macos-x64.zip` | macOS Intel (**BETA**, untested, when built) | `romsetbor` standalone with the 7 main engines plus docs/shaders |

Download `SHA256SUMS.txt` from the release and verify every downloaded asset.
Linux and macOS packages are built by GitHub Actions on release publication;
the Windows package is the primary tested build.

## What's new in 1.0 beta 3

### Stuck-game fixes and auto-start

* `--auto-start` / gameplay-test now chooses the first playable level set in
  the Game Mode menu instead of a scene-only set, so **Kill Ryu 2** and
  **Mortal Kombat Konquest** reach `Gameplay OK` on all 7 main engines.
  Auto-start also drives level-based custom menus (movement and confirm keys,
  e.g. **Downtown Nekketsu**'s endlevel branch menus), and shortens the
  select-ready delay under `--auto-start` only. Normal play is unchanged.
* State detection treats a level in a `MENU`/`TITLE` set as a menu screen only
  when its own level file or branch is menu/title/select, so real stage
  branches in **Downtown Nekketsu** are reported as gameplay.
* Engine 4153 accepts the `A1` cancel alias (already accepted by 3711 and
  newer engines), matching `A`; **Downtown Nekketsu** reaches `Gameplay OK` on
  4153/6391/7555/7735/8025/8025_webm.

### Engine compatibility fixes

* **Mortal Kombat - The Chosen One** reaches `Gameplay OK` on engine **7735**:
  engines 7530/7555/7735 map the legacy layout constants (`PLAYER_MIN_Z`,
  `PLAYER_MAX_Z`, `MAX_WALL_HEIGHT`, panel/hole/shadow/mirror Z constants,
  `TYPE_MAX`) in `openborconstant()` as 8025 and older builds already did;
  the 10-game 7735 regression passes.
* **Power Rangers It's Morphin' Time**: all engines now warn and skip an
  undefined model-file `load` dependency instead of aborting; engines
  7530/7555/7735/8025 restore the legacy `openborvariant("cheats")` variable;
  engines 6325-8025 return 0 for `xpos`/`ypos` while no level is loaded instead
  of throwing a script exception. Both the original PACK and a fixed PACK reach
  `Gameplay OK` on 6330/6391/7555/7735/8025/8025_webm (chosen 8025).
* **Engine 3711 limits**: wall limit raised from 40 to **256**, with extra
  walls skipped after a single warning instead of aborting the level load
  (**Classic Fantasy Advanced Alpha**). Colourmap/remap failures now warn and
  skip with the 4153 palette fallback instead of aborting the model load
  (**Knights and Dragons - The Endless Quest v3.3**), and the fixed-size
  layer, panel/panel-order, hole, spawn and palette limits warn once per level
  and skip extras instead of failing `load_level`.

### Move macros

* New read-only per-game file `<game>.macros.json` next to the pak (or
  `--macros <file>`) maps a physical gamepad button/combo or keyboard key to a
  sequence of OpenBOR inputs (`U D F B UF UB DF DB`, `A A2 A3 A4 J S SP`, `+`
  chords, `-` neutral) with optional per-step `delay`/`hold` frames.
  Per-character filtering is case-insensitive; `F`/`B` resolve against the
  character's facing on every step. Bad JSON/entries warn and skip; no file
  leaves normal play unchanged.
* Implemented in all 43 engine builds via `common/fb_macros_impl.h` at the
  engine's own `com`/`check_combo` input point. `--macro-test` writes
  `ROMBOR_MACRO_JSON` lines to `OpenBorLog.txt` and stderr. See
  [docs/macros.md](docs/macros.md).

### Capture fixes

* Auto-capture now holds Start/confirm on stage screens (and Start/A on
  game-over screens) until the candidate is collected, accepts dark
  game-over screens with bright text, keeps the first stage/game-over
  candidate, and needs 3 stable offers for stage screens. Custom level-based
  stage/mode menus in a MENU/TITLE set are reported as `stage` when their level
  file or branch is named `menu` or `sel`.
* `--capture-force-gameover` (config `capture_force_gameover`) forces a game
  over after the gameplay candidate/time so `gameover.png` is captured
  quickly; newer engines use `level->force_gameover`, 3711/4153 clear/kill/end
  the level directly.
* `--capture-timeout <sec>` (config `capture_timeout`) makes the auto-capture
  timeout configurable (defaults stay 90 s total and 30 s game-over wait).

### Save states, rewind and pak preparation (AnyBOR ideas)

* **10 save-state slots** per main engine (3711 4153 6391 7555 7735 8025
  8025_webm, plus full-build 6330): F5 save, F6 next slot, F7 load, F1 menu
  entries. State files live in the active engine's writable Saves directory as
  `state_slot_NN.rbst`; each records format version, engine id and original
  pak hash/size and refuses mismatched loads with an on-screen/log message.
* **Rewind** is OFF by default; `--rewind` / `rewind=on` / F1 option enables an
  in-memory ~3 s page-shared history; hold Backspace (`--rewind-key`) to rewind
  and release to resume.
* **Pak preparation**: optional per-game `<game>.pak.ini`
  header/byte-range/word-swap transforms and in-memory damaged-PACK signature
  repair after directory/GIF/PNG validation (private cache copy under
  `OpenBOR/pakcache/`; source pak untouched). Detection adds `.anybor` /
  `engine=` hints, UTF-16LE executable build tags and bounded
  multi-executable scanning.
* Design follows AnyBOR (retrodiv, BSD-3-Clause), credited in
  [CREDITS.md](CREDITS.md); see [docs/savestates.md](docs/savestates.md) and
  `docs/ROMSETBOR_OPTIONS.md`.

### Tested games, builds and updater

* Tested games now **523** recorded games with **521** gameplay passes and 294
  passing all recorded tests; see [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).
* Rebuilt all 7 main + 36 extra engines (43 builds), both standalone
  executables, both libretro DLLs and `romsetbor-updater.exe` with zero source
  warnings. Windows x64 release zip built and smoke-tested (three games,
  including a save/load smoke); installed to the Romset Studio emulator folder
  with backup.
* Version label updated to **1.0 beta 3** in binaries, libretro metadata and
  docs. The self-updater parses `1.0 beta 3`, `v1.0-beta3` and
  `1.0.0-beta.3` equivalently, sees beta 3 as equal to its own tag and newer
  than `v1.0-beta2` (1.0 beta 2).

## Install and run

* **Windows x64**: unzip `RomsetBOR-1.0-beta3-win64.zip` and run
  `romsetbor.exe "Game.pak"` (or `romsetbor_full.exe` for all 43 builds). Keep
  the executables, DLLs/INFO files, `romsetbor-updater.exe`, shaders and
  `gamecontrollerdb.txt` together.
* **Linux x64 (BETA)**: install runtime SDL2 and OpenGL
  (`sudo apt-get install libsdl2-2.0-0 libgl1 libgl1-mesa-dri` on
  Debian/Ubuntu), extract the tarball, `chmod +x romsetbor` and run
  `./romsetbor "Game.pak"`.
* **macOS (BETA, untested, unsigned)**: `brew install sdl2`, unzip the archive
  for your CPU, then clear quarantine with
  `xattr -dr com.apple.quarantine ./romsetbor` or right-click -> **Open**.
  Run `./romsetbor "Game.pak"`.

More detail, the full flag table and build instructions are in
[README.md](README.md), [docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md)
and [CHANGES.md](CHANGES.md). Tested games are listed in
[docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).

## Feedback

Report issues at <https://github.com/emperorgr/RomsetBOR/issues>. Include the
version (**RomsetBOR 1.0 beta 3**), platform, engine build if known, game name
and steps to reproduce. Do not upload copyrighted game paks.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). Save states/rewind and
pak preparation follow ideas from **AnyBOR** (retrodiv, BSD-3-Clause). The
OpenBOR BSD 3-clause licence and original notices are kept in
[LICENSE](LICENSE); full attribution and third-party library licences are in
[CREDITS.md](CREDITS.md). The complete dated history is in
[CHANGES.md](CHANGES.md).
