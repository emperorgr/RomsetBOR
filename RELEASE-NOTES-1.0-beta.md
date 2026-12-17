# RomsetBOR 1.0 beta — release notes

**Release label:** RomsetBOR 1.0 beta (the Romset Studio application keeps its
own 1.0.0 version; each bundled engine keeps its upstream build number).

**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR is a multi-engine OpenBOR host fork of FartsBOR/OpenBOR, made for
Romset Studio but usable standalone. This is the first public release.

## Downloads

| Asset | Platform | Contents |
|---|---|---|
| `RomsetBOR-1.0-beta-win64.zip` | Windows x64 (supported) | `romsetbor.exe` (7 main engines), `romsetbor_full.exe` (43 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-1.0-beta-linux-x64.tar.gz` | Linux x64 (**BETA**) | `romsetbor` standalone with the 7 main engines plus docs/shaders |
| `romsetbor-1.0-beta-macos-arm64.zip` | macOS Apple Silicon (**BETA**, untested) | `romsetbor` standalone with the 7 main engines plus docs/shaders |
| `romsetbor-1.0-beta-macos-x64.zip` | macOS Intel (**BETA**, untested, when built) | `romsetbor` standalone with the 7 main engines plus docs/shaders |

Download `SHA256SUMS.txt` from the release and verify the archive before use.
The Linux and macOS packages are built automatically by GitHub Actions on
release publication; the Windows package is the primary tested build.

## Highlights

* **Engine choice and 43 builds** — 7 main engines (3711, 4153, 6391, 7555,
  7735, 8025, 8025_webm) and 43 in the full flavour, selected automatically from
  pak contents, a `[ob<build>]` file-name tag, or `--engine`. `--detect-build`
  and `--detect-build-batch` analyse mod vocabularies.
* **64-bit pak reader and path fixes** — native x86_64 builds with 64-bit PNG
  `UInt64` handling, 64-bit PAK32 reader for multi-gigabyte paks (including
  Final Fight LNS V04.3 on engine 6330), cached large-PAK header lookup,
  1024-byte path buffers, and the NUL `getNewLineStart` hang fix for Knights Of
  Valour binary text files.
* **Compatibility** — read-only SPAK containers (3711/4153), validated pak
  offset shim, Knights Of Valour biased-pak profile on 4153 with detector /
  character-list signature checks, 8025 legacy GIF/BMP/PCX assets and hashed
  pak index, per-game profiles, `know` model aliases, duplicate-background
  tolerance, 2009-era layer functions, LNS entity fields, and the LNS
  deferred-load crash fix.
* **Skip intro and auto-start** — `--skip-intro` skips logos, intros and
  level-order cut scenes; `--auto-start` advances title screens to the menu.
* **Scorer helper-animation crash fix** — helper-only animationscripts without
  a `main` entry no longer raise exceptions on 4153/3711.
* **Cheats** — `--cheat-lives`, `--cheat-credits` (keeps the high-water maximum
  credits), `--cheat-health`, `--cheat-onehit`, `--unlock-secrets`,
  `--start-as <character>`, `--allow-cheats` and `--cheat-status`, for the 7
  main engines and engine 6330. NULL-animation guards and missing-asset checks
  prevent the Mighty / LSK_Fest / Shiva And Lisa crashes; utility/weapon models
  are filtered out of character detection.
* **Helpers and media** — F1 options/move-list menu (pauses; players 1–4),
  F2 last-input strip, OpenGL renderer with bundled `.glslp` shader presets,
  scaling/aspect controls, screenshots (F12), auto-capture with scored PNGs,
  video recording/auto-clip through external ffmpeg, mute/audio switches,
  translation tables and `--dump-text`, and read-only asset extraction.
* **Controllers and input** — `gamecontrollerdb.txt`, raw joystick fallback,
  hot-plug, GUID-locked `romsetbor_controls.ini`, macros, `--list-pads`,
  `--pad-test`, and the Select+Start Exit-game hold (with `--quick-exit`).
* **Gameplay test and libretro** — `--gameplay-test <json>` play-like driver
  and verdicts; self-contained Windows x64 libretro cores (`romsetbor_libretro.dll`
  and `romsetbor_full_libretro.dll`).
* **Self-update (Windows only)** — F1 menu Check for updates, Check at startup
  (OFF by default) and Rollback last update, with release notes, Yes/No
  confirmation, SHA-256 verification, hidden `romsetbor-updater.exe` swap and
  `backups\updates\<timestamp>\` backups. Hidden when launched from Romset
  Studio. Linux/macOS builds compile self-update out.
* **Release hygiene** — zero-warning Windows x64 builds, 50/50 engine start
  verification, documentation refresh, and per-file shader licence headers.

## Tested games

See [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md) for the generated
compatibility table. The current test-results database has **459 games**:
**457** reach `Gameplay OK`, **268** pass all recorded tests, and **191** are
listed under Other results with notes (including 2 games that load but do not
reach gameplay and rows where a cheat was not applicable or not observed).

## Install and run

* **Windows x64**: unzip `RomsetBOR-1.0-beta-win64.zip` and run
  `romsetbor.exe "Game.pak"` (or `romsetbor_full.exe` for all 43 builds). Keep
  the executables, DLLs/INFO files, `romsetbor-updater.exe`, shaders and
  `gamecontrollerdb.txt` together.
* **Linux x64 (BETA)**: install runtime SDL2 and OpenGL
  (`sudo apt-get install libsdl2-2.0-0 libgl1 libgl1-mesa-dri` on
  Debian/Ubuntu), extract the tarball, `chmod +x romsetbor` and run
  `./romsetbor "Game.pak"`.
* **macOS (BETA, untested, unsigned)**: `brew install sdl2`, unzip the archive
  for your CPU, then clear quarantine with
  `xattr -dr com.apple.quarantine ./romsetbor` or right-click → **Open**.
  Run `./romsetbor "Game.pak"`.

More detail, the full flag table, build instructions, Linux/macOS BETA notes
and known limitations are in [README.md](README.md). The option reference is in
[docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md).

## Feedback

Report issues and BETA feedback at
<https://github.com/emperorgr/RomsetBOR/issues>. Include the version
(**RomsetBOR 1.0 beta**), platform, engine build if known, game name and steps
to reproduce. Do not upload copyrighted game paks.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). The OpenBOR BSD 3-clause
licence and original notices are kept in [LICENSE](LICENSE); full attribution
and third-party library licences are in [CREDITS.md](CREDITS.md). The complete
dated history is in [CHANGES.md](CHANGES.md).
