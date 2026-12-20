# RomsetBOR 1.0 beta 4

**RomsetBOR** is a multi-engine OpenBOR host: one program that carries several
official OpenBOR engine builds and starts each game with the build it was
designed for. The engine is chosen from a `[ob<build>]` file-name tag, from the
game's contents (`--detect-build`), or by hand (`--engine`). Version **1.0
beta 4** is the fourth public release of the fork.

RomsetBOR is a fork of **FartsBOR** and **OpenBOR**, made for **Romset Studio**
but fully usable standalone. Repository:
<https://github.com/emperorgr/RomsetBOR>.

RomsetBOR is an independent project and is not affiliated with or endorsed by
the OpenBOR Team, Senile Team or the FartsBOR author. The **1.0 beta 4** label is
the RomsetBOR release label; Romset Studio keeps its own version 1.0.0 and
every bundled engine keeps its own upstream build number.

## Downloads and install

Release assets are attached to the GitHub release and listed in
`SHA256SUMS.txt`:

* `RomsetBOR-1.0-beta4-win64.zip` — Windows x64 (supported), 7 main engines plus the 43-build
  full executable, libretro cores, updater, shaders and docs.
* `romsetbor-1.0-beta4-linux-x64.tar.gz` — Linux x64 **BETA, untested** standalone build
  with the 7 main engines.
* `romsetbor-1.0-beta4-linux-arm64.tar.gz` — Linux ARM64 **BETA, untested**
  standalone build (Raspberry Pi 64-bit / ARM64 handhelds).
* `romsetbor-1.0-beta4-macos-arm64.zip` (and `romsetbor-1.0-beta4-macos-x64.zip`
  when built) — macOS **BETA, untested** standalone builds with the 7 main engines.
* `romsetbor-1.0-beta4-libretro-linux-x64.zip`,
  `romsetbor-1.0-beta4-libretro-linux-arm64.zip`,
  `romsetbor-1.0-beta4-libretro-macos-arm64.zip`,
  `romsetbor-1.0-beta4-libretro-macos-x64.zip` — **BETA, untested** RetroArch
  cores (7 main engines) with `.info` files.
* `romsetbor-1.0-beta4-libretro-android-arm64.zip` — **BETA, untested,
  best-effort** RetroArch Android arm64 core (`romsetbor_libretro_android.so`,
  Android 8.0+) with `.info`; built when the Android CI job succeeds.
* `romsetbor-1.0-beta4-libretro-windows-x64.zip` — **BETA, untested** Windows x64
  libretro-only package (`romsetbor_libretro.dll` + `.info`, plus the 43-engine
  `romsetbor_full_libretro.dll` + `.info`), built locally and attached to the
  release by hand; the same DLLs are also in `RomsetBOR-1.0-beta4-win64.zip`.

### Platform table

| Platform | Packages | Status |
|---|---|---|
| Windows x64 | `RomsetBOR-1.0-beta4-win64.zip`, `romsetbor-1.0-beta4-libretro-windows-x64.zip` (local) | **Supported** (standalone), **BETA, untested** (libretro) |
| Linux x64 | `romsetbor-1.0-beta4-linux-x64.tar.gz`, `romsetbor-1.0-beta4-libretro-linux-x64.zip` | **BETA, untested** (CI-built) |
| Linux ARM64 (Raspberry Pi 64-bit, ARM64 handhelds) | `romsetbor-1.0-beta4-linux-arm64.tar.gz`, `romsetbor-1.0-beta4-libretro-linux-arm64.zip` | **BETA, untested** (best-effort CI) |
| macOS arm64 / x64 | `romsetbor-1.0-beta4-macos-{arm64,x64}.zip`, `romsetbor-1.0-beta4-libretro-macos-{arm64,x64}.zip` | **BETA, untested**, unsigned (x64 best-effort CI) |
| Android arm64 (RetroArch) | `romsetbor-1.0-beta4-libretro-android-arm64.zip` | **BETA, untested**, best-effort CI, Android 8.0+ |
| RetroArch (Linux/macOS/Windows/Android) | matching `romsetbor-1.0-beta4-libretro-<platform>.zip` | **BETA, untested** (Windows DLLs already in Windows zip) |

Detailed install notes for Raspberry Pi, Linux handhelds, RetroArch and
Android are in [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md); all of those
platforms are marked **BETA/untested**.

### Windows x64 (supported)

1. Extract `RomsetBOR-1.0-beta4-win64.zip` to any folder. Keep `romsetbor.exe`,
   `romsetbor_full.exe`, the `.dll`/`.info` files, `romsetbor-updater.exe`,
   `gamecontrollerdb.txt`, `shaders/` and `docs/` together.
2. Run a game:

   ```bat
   romsetbor.exe "C:\Games\My Game\My Game.pak"
   romsetbor.exe "My Game.pak" --engine 4153
   romsetbor.exe "C:\Games\MyGameFolder"
   romsetbor.exe "C:\Games\MyGameFolder\data"
   romsetbor.exe "C:\Games\MyGame.zip"
   romsetbor_full.exe "My Game.pak"
   ```

   `romsetbor.exe` has the 7 main engines. `romsetbor_full.exe` has the same
   games plus 36 extra OpenBOR builds (43 total). `--list-engines` prints the
   builds in the executable. An unpacked game folder (containing
   `data/models.txt`, or its `data` folder itself) and a single-game `.zip`
   (containing one `.pak` or one `data/` tree) are accepted wherever a `.pak`
   is accepted, in the standalone program and the libretro cores.
3. Settings, saves and logs go to `OpenBOR\<engine>\` next to the executable;
   use `--save-dir <dir>` to keep them elsewhere. The game folder or ZIP is
   read-only: saves/logs and the `OpenBOR\zipcache\<hash>\` extraction cache
   stay under the writable save directory, never next to the zip. A
   `LICENSES.txt` notice file is written to the save directory on first run
   (only when missing or outdated); `--licenses` prints the embedded text.
4. The F1 menu includes the Windows-only self-update entries: Check for
   updates, Check at startup (OFF by default) and Rollback last update.
   Updates verify `SHA256SUMS.txt` and swap through `romsetbor-updater.exe`
   after exit, backing up to `backups\updates\<timestamp>\`.
5. Verify downloads against the release `SHA256SUMS.txt`.

### Linux x64 (BETA, untested)

The Linux build is CI-built and marked **BETA, untested**; the Windows build is the
primary tested release. Self-update is not available on Linux (it is
Windows-only); download new releases manually.

1. Install runtime dependencies (Debian/Ubuntu package names):

   ```sh
   sudo apt-get install libsdl2-2.0-0 libgl1 libgl1-mesa-dri
   ```

   On other distributions install the SDL2 runtime and Mesa/OpenGL runtime
   (for example `sdl2` and `mesa` on Fedora/Arch).
2. Extract and run:

   ```sh
   tar -xzf romsetbor-1.0-beta4-linux-x64.tar.gz
   cd romsetbor-1.0-beta4-linux-x64
   chmod +x romsetbor
   ./romsetbor --version
   ./romsetbor "/path/to/My Game.pak"
   ```

   `--list-engines` shows the 7 main builds. Settings, saves and logs go to
   `OpenBOR/<engine>/` under the current working directory unless `--save-dir`
   is given. Report Linux issues through GitHub Issues.

### macOS arm64 / x64 (BETA, untested)

macOS builds are CI-built, **unsigned**, and **untested** by the release
maintainer. Treat them as BETA and report problems through GitHub Issues.

1. Install SDL2 at runtime if it is not already present:

   ```sh
   brew install sdl2
   ```

2. Unzip the archive for your Mac (`macos-arm64` for Apple Silicon,
   `macos-x64` for Intel), then clear the quarantine flag because the binary
   is not signed/notarized:

   ```sh
   xattr -dr com.apple.quarantine ./romsetbor
   ```

   Alternatively, right-click (Control-click) `romsetbor` in Finder, choose
   **Open**, and confirm. You can also use System Settings → Privacy & Security
   → **Open Anyway**.
3. Run:

   ```sh
   ./romsetbor --version
   ./romsetbor "/path/to/My Game.pak"
   ```

   Settings, saves and logs go to `OpenBOR/<engine>/` under the current working
   directory unless `--save-dir` is given. Self-update is Windows-only;
   macOS builds have no update menu. Report macOS issues through GitHub Issues
   with your macOS version and CPU type.

### Linux ARM64 — Raspberry Pi / Linux handhelds (BETA, untested)

The Linux ARM64 standalone build requires a 64-bit userland (Raspberry Pi OS
64-bit, Ubuntu 24.04 arm64 or a similar glibc ARM64 handheld image); 32-bit
ARM and musl-only images are not supported.

1. Install the SDL2/OpenGL runtime (`libsdl2-2.0-0 libgl1 libgl1-mesa-dri` on
   Debian/Ubuntu).
2. Extract `romsetbor-1.0-beta4-linux-arm64.tar.gz`, `chmod +x romsetbor` and
   run `./romsetbor --version`. Use `--save-dir ~/.romsetbor` (or a writable
   SD-card directory) on read-only/portable setups, and `--video-driver sdl`
   if OpenGL is unavailable.
3. On RetroArch/Lakka-style handheld images use the ARM64 libretro core
   package instead of the standalone binary.

This platform is **BETA and untested**; see
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md) for the full Raspberry Pi and
Linux handheld notes.

### RetroArch / libretro cores (BETA, untested)

`romsetbor_libretro.so` (Linux x64/ARM64), `romsetbor_libretro.dylib` (macOS
arm64/x64), `romsetbor_libretro.dll` (Windows x64) and
`romsetbor_libretro_android.so` (Android arm64) each come with
`romsetbor_libretro.info`. Copy the core and `.info` into RetroArch's `cores/`
directory (for Android keep the `_android.so` name; build targets Android 8.0+
/ API 26 arm64 only), then select **Load Core → RomsetBOR** and load a `.pak`,
unpacked game folder or single-game `.zip` by full path. On Windows the DLLs
are already inside `RomsetBOR-1.0-beta4-win64.zip`; the separate Windows
libretro zip is built locally with `tools/build-libretro-windows-release.sh`
and attached at release time with `tools/attach-release-asset.sh` (see
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md)). All libretro builds remain
**BETA and untested** on non-Windows platforms.

## Engines

| Executable / core | Engines |
|---|---|
| `romsetbor.exe`, `romsetbor_libretro.dll` | 7 main builds: **3711, 4153, 6391, 7555, 7735, 8025, 8025_webm** |
| `romsetbor_full.exe`, `romsetbor_full_libretro.dll` | **43 builds**: the same 7 plus 36 extra tagged builds (4432 ... 7530) |

* **3711** is the oldest build in both executables.
* **8025_webm** is build 8025 with WebM/VP8 video playback.
* `engine=auto` scores every build in the executable by design detection. In
  `romsetbor_full` the 36 extra builds take part in that scoring, but they are
  never tried as a blind fallback: if the detected extra build cannot load the
  game, only the 7 main builds are tried next. `--auto-legacy` restricts
  `engine=auto` to the main builds. Any build can be forced with
  `--engine <build>`, a `[ob<build>]` file-name tag, or the libretro core
  option.
* Each engine writes its settings, saves and logs below `OpenBOR/<engine>/`;
  saves are not portable between engine builds.

## What's new in 1.0 beta 4

Everything below was added after the FartsBOR fork; see
[CHANGES.md](CHANGES.md) for the full dated list and
[RELEASE-NOTES-1.0-beta4.md](RELEASE-NOTES-1.0-beta4.md) for the release summary.

### New in 1.0 beta 4

* **New platforms (BETA, untested)** — Linux ARM64 standalone and libretro cores
  for Linux x64, Linux ARM64, macOS arm64/x64, Android arm64 and Windows x64;
  see [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).
* **Loose folders, ZIP games and licence file** — unpacked game folders
  (a folder with `data/models.txt`, or its `data` folder) and single-game
  `.zip` files (one `.pak` inside or one `data/` tree) work in the standalone
  program and libretro cores for the 7 main engines and all shared-code extra
  builds. Game folders stay read-only; ZIPs are extracted to a hash-keyed,
  size-capped private cache under `<save dir>/OpenBOR/zipcache/`, never next
  to the zip. Detection accepts folder/zip content, file-name tags and
  adjacent executable build tags. `LICENSES.txt` is written to the writable
  save dir on first run when missing/outdated and embedded in the binaries
  (`--licenses` prints it). Save-state heap sizing was reviewed; per-game
  learned peak-heap sizing was skipped because the current snapshots size to
  the live arena (not a fixed peak-derived capacity), so it would not reduce
  memory or save-state size without changing heap semantics.
* **Save states, rewind and pak preparation** — 10 save-state slots per main
  engine (and 6330) with F5 save, F6 next slot, F7 load and F1 menu entries;
  optional OFF-by-default hold-to-rewind history (`--rewind`, hold Backspace);
  in-memory damaged-PACK signature repair; optional `<game>.pak.ini`
  header/byte-range/word-swap transforms; `.anybor` and `engine=` detection
  hints plus UTF-16LE build-tag and bounded multi-executable scanning. See
  [docs/savestates.md](docs/savestates.md) and the AnyBOR credit in
  [CREDITS.md](CREDITS.md).
* **Move macros** — per-game `<game>.macros.json` for one-button specials with
  facing-aware input injection and `--macro-test` JSON logs; see
  [docs/macros.md](docs/macros.md).
* **Stuck-games and compatibility fixes** — `--auto-start` picks the first
  playable level set and drives custom menus (Kill Ryu 2, Mortal Kombat
  Konquest, Downtown Nekketsu); engine 4153 accepts the `A1` cancel alias;
  legacy layout constants in 7530/7555/7735 fix Mortal Kombat - The Chosen One
  on 7735; undefined model `load` dependencies warn and skip; legacy
  `openborvariant("cheats")` restored and `xpos`/`ypos` return 0 before a level
  (Power Rangers fixes).
* **Engine 3711 limits** — wall limit raised to 256; colourmap/remap failures
  and excess layers, panels, holes, spawns and palettes warn and skip instead
  of aborting the level load (Classic Fantasy Advanced Alpha, Knights and
  Dragons).
* **Capture fixes** — reliable stage/game-over capture, `--capture-timeout`
  and `--capture-force-gameover`.
* **Version / updater / tested games** — release label **1.0 beta 4**, tag
  `v1.0-beta4` (semver `1.0.0-beta.4`); tested games now **523** recorded
  games with **521** gameplay passes and 294 passing all recorded tests; see
  [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).

### Engine choice, builds and detection

* **Multi-engine selection and 43 builds** — 7 main engines in `romsetbor.exe`
  and 43 in `romsetbor_full.exe`; automatic scoring from mod contents, `[ob<build>]`
  file-name tags, explicit `--engine`, `--list-engines`, and `--detect-build` /
  `--detect-build-batch` vocabulary detection with confidence scores.
* **Engine 6330 support** — used by Final Fight LNS V04.3 and Napalm Hack:
  deferred `load` model cache, 64-bit PAK32 reader, large-PAK header index,
  startup lifecycle logs, skip-intro/auto-start, and ported direct cheats,
  unlock-secrets and start-as hooks.
* **Designed-build detection** — command/menu/script vocabularies generated
  from engine sources, hints from logs/exe names/file-name tags, newest-on-tie
  auto rule and `--auto-legacy` for the old rule.

### 64-bit fixes, pak readers and compatibility

* **64-bit `SInt64`/`UInt64` fixes** — native x86_64 Windows builds, backported
  upstream typedefs to every engine so `SwapMSB64()` is no longer truncated;
  fixes PNG signature checks (Shell Shocked / 7735 crash) and 64-bit large-pak
  `lseek`.
* **64-bit PAK32 reader** — engine 6330 reads Final Fight LNS V04.3's 2.7 GiB,
  68,564-entry archive with `long long` offsets and caches the PAK header once
  for name lookups instead of re-reading the full header per file.
* **1024-byte path buffers** — widened `dirExists`/`getPakName` in all engines
  so long save paths (Scorer and app-style save directories) load and play.
* **NUL `getNewLineStart` hang fix** — text readers advance one byte on a NUL
  instead of returning 0, and `init_videomodes` stops on a zero advance;
  fixes Knights Of Valour hanging on binary `video.txt` / encrypted data.
* **SPAK reader** — read-only support for the obfuscated `SPAK` container used
  by some games (Night Slashers X 2021, Infection 2720) in engines 3711/4153.
* **PAK offset shim and Knights Of Valour profile** — validated 32-bit base
  offsets for Valley-era paks (Warriors of Fate 2013), plus a Knights Of Valour
  profile for engine 4153 that accepts the consistent `0x220d9` biased offsets;
  the build detector and `--list-characters` confirm the bias with the first
  file's signature at offset 8.
* **8025 legacy assets and hashed pak index** — restored static GIF/BMP/PCX
  loaders and Adam7 PNG decoding, legacy sprite fallbacks, `SAMPLE_*` and old
  layout constants, tolerant `delay`/`cancel` parsing, safe `@script`/palette
  loading, and the direct PAK hash index enabled (large paks load in seconds).
* **Per-game compatibility profiles** — `Ghosts 'N Demons` empty-value
  leniency and `Final Fight LNS` 60-minute startup window, passed through
  `ob_engine_settings.compat_profile`.
* **LNS deferred-load crash fix** — deferred `load` models are resolved on
  demand in `findmodel_cached()` and select navigation, so the roster is not
  parsed up front; Napalm and V04.3 reach gameplay without the NULL dereference.
* **Scorer helper-script crash fix** — animationscript execution checks for a
  `main` entry before running, so helper-only animation scripts no longer raise
  script exceptions on 4153/3711.
* **Other engine compatibility** — `#import` in 3711, `know` model aliases,
  duplicate `background` tolerance, 2009-era layer property functions, LNS
  entity/layer fields, sprite-offset gfx properties, and zero-warning release
  builds across all four Windows binaries.

### Gameplay helpers, cheats and input

* **Direct cheats** — `--cheat-lives`, `--cheat-credits` (high-water mark so
  credits never drop below the level-set maximum), `--cheat-health`,
  `--cheat-onehit`, `--unlock-secrets`, `--start-as <character>` and
  `--allow-cheats`; implemented for the 7 main builds and engine 6330.
* **Crash-safe cheats and unlocks** — NULL-animation guards in `player_think`
  and `adjust_base` (fixes Mighty/LSK_Fest crashes), missing-asset pre-checks in
  unlock-secrets, utility/weapon model filtering, quoted-name handling and
  start-as validation. `--list-characters` prints the playable roster as JSON
  and `--cheat-status <file>` records live state.
* **Skip-intro and auto-start** — `--skip-intro` skips logos, intro scenes and
  level-order cut scenes; `--auto-start` drives title, mode/select and
  level-based custom menus with Start/movement/confirm input until gameplay
  starts (first playable mode; normal play unchanged).
* **Gameplay test** — `--gameplay-test <json>` forces skip-intro,
  plays stage 1 with a play-like input pattern, and passes only after real
  level play with entities and advancing frames; detects black/frozen screens,
  menu returns, early game over, engine exit and frame hangs.
* **Controls INI and quick exit** — `romsetbor_controls.ini` maps players 1-4
  by GUID, deadzone, raw joystick buttons/axes/hats, macros and keyboard. The
  Exit-game combo defaults to **Select+Start** (held 2 s) and is active with
  `--quick-exit`; Esc remains an independent close shortcut.
* **F1/F2 overlays** — F1 pauses and shows the options/move-list menu (player
  1-4 switch, Windows self-update entries), F2 toggles the last-input strip.
  Move lists are implemented for the 7 main builds.
* **Move macros** — per-game `<game>.macros.json` next to the pak (or
  `--macros <file>`) maps a physical button/combo or keyboard key to a sequence
  of OpenBOR inputs (`D`, `DF`, `F`, `A`, …), facing-relative forward/back,
  per-character filtering and `--macro-test` JSON logs. Feeds the engine's own
  `com`/`check_combo` path; no file means no behaviour change. See
  [docs/macros.md](docs/macros.md).

### Media, shaders, translation and tooling

* **OpenGL and shaders** — libretro `.glslp` presets, width-based
  `--shader-auto`, integer/fit/stretch scaling, aspect modes, F3/F4 controls
  and offline `--render-preview`.
* **Captures and video snap** — F12 screenshots, `--auto-capture
  title,select,gameplay,gameover,stage` with scored PNGs and `capture.json`,
  `--capture-timeout`, `--capture-force-gameover`, F9/`--auto-clip [seconds]` /
  `--auto-clip-gameplay` through external ffmpeg, `--capture-mute on|off`,
  `--capture-audio on|off`, `--capture-shader` and saving screenshots together
  with a finished clip. Video recording and auto-clip require an external
  `ffmpeg` (not bundled); on non-Windows BETA builds frame capture uses the
  raw-file fallback.
* **Translation** — `--translation` UTF-8 table, `--dump-text` string capture,
  ASCII transliteration into the engine bitmap font.
* **Asset extraction** — `--extract-assets <pak|dir|zip> <outdir>` exports
  images and `assets.json` read-only.
* **Libretro cores** — Windows x64 `romsetbor_libretro.dll` and
  `romsetbor_full_libretro.dll`, plus BETA Linux x64/ARM64, macOS arm64/x64
  and best-effort Android arm64 7-engine cores with `.info` files; Windows
  DLLs are self-contained (no `libwinpthread-1.dll`). Engine choice as core
  option; `.pak`, unpacked folder and single-game `.zip` content. See
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md) for install notes.

### Self-update menu (Windows only)

The F1 options menu checks the latest GitHub release
(`emperorgr/RomsetBOR`, override with `ROMSETBOR_UPDATE_API_BASE`), shows
version and release notes, asks Yes/No, verifies the zip against
`SHA256SUMS.txt` and swaps after exit through hidden `romsetbor-updater.exe`.
Engine files are backed up under `backups\updates\<timestamp>\` and rollback
restores the newest backup. Optional `check_updates_at_startup` (OFF by
default) is stored in `romsetbor.ini`; games, paks, `Saves\`, `captures\` and
config are never modified. The menu is hidden/disabled when launched by Romset
Studio (`ROMSET_STUDIO_LAUNCH=1` or `--studio-launch`). **Self-update is
Windows-only**: Linux and macOS BETA builds compile it out and have no update
menu or updater helper.

## Command-line flags

All options can also be set as keys in `romsetbor.ini` (hyphens or underscores
are accepted), except the run modes (`--list-*`, `--pad-test`, detection,
extraction and preview). Options marked Windows-only only do work in the
Windows standalone build.

| Option | Meaning |
|---|---|
| `<game.pak\|folder\|zip>` | Game pak, unpacked folder (or its `data` folder) or single-game `.zip` to run. |
| `--engine <name>` | `auto` (default) or a build from `--list-engines`. |
| `--list-engines` | Print the engine builds in this executable (one per line, `auto` is not listed) and exit. |
| `--list-pads` | Print connected pads as JSON and exit (no window). |
| `--pad-test` | Live input diagnostics window; Esc exits. |
| `--config <file>` | Load `romsetbor.ini` (default: next to the exe or save dir). |
| `--controls <file>` | Controller mapping file (default `<save dir>/romsetbor_controls.ini`). |
| `--allow-cheats` | Ignore a mod's `nocheats` setting and expose the engine Cheats menu. |
| `--skip-intro` | Skip the startup logo, intro scene(s) and level-order cut scenes. |
| `--auto-start` | Drive title/select/level-based menus until gameplay starts; first playable mode. |
| `--fast-forward-key <key>` | Fast-forward key (default `Tab`, `none` disables). |
| `--ff-speed <2-8>` | Fast-forward multiplier (default `4`). |
| `--ff-toggle` | Fast-forward toggles instead of holding. |
| `--quick-exit` | Enable quick exit (configured key or Select+Start held 2 s). |
| `--quick-exit-key <key>` | Quick-exit key (default `Esc`). |
| `--skip-outro` | Skip the quit/credits outro. |
| `--skip-endings` | Skip trailing endings, Hall of Fame and credits. |
| `--check-updates-at-startup` | Check release metadata once at startup (Windows-only; config key `check_updates_at_startup`, OFF by default). |
| `--check-updates` | Check the latest release and print JSON metadata (Windows-only, no download). |
| `--install-update` | Verify/download/stage an update and exit for `romsetbor-updater.exe` (Windows-only). |
| `--rollback-update` | Restore the newest `backups\updates\<timestamp>` backup via the helper (Windows-only). |
| `--studio-launch` | Hide/disable self-update (same as `ROMSET_STUDIO_LAUNCH=1`). |
| `--update-menu-dump` | Print the self-update menu state and exit (diagnostic). |
| `--save-check-at-startup on\|off` | Save the new option without touching other config lines (diagnostic). |
| `--cheat-lives` | Keep lives at the highest value seen (main builds and 6330). |
| `--cheat-credits` | Keep credits at the level-set maximum (main builds and 6330). |
| `--cheat-health` | Keep player health at the model maximum (main builds and 6330). |
| `--cheat-onehit` | Enemies stay at 1 HP, so the first hit kills (main builds and 6330). |
| `--unlock-secrets` | Make secret/hidden playable models selectable (main builds and 6330). |
| `--start-as <name>` | Skip the select screen and start P1 as this model; `random` picks a seeded random selectable player. |
| `--cheat-status <file>` | Append JSON cheat/state lines for tests and Romset Studio. |
| `--macros <file>` | Load a move-macro JSON file instead of `<game>.macros.json` (read-only; see [docs/macros.md](docs/macros.md)). |
| `--macro-test` | Log macro triggers, per-frame injected inputs and recognised specials as `ROMBOR_MACRO_JSON` lines. |
| `--list-characters <pak\|dir\|zip>` | Print playable characters as JSON and exit. |
| `--translation <file>` | Load a UTF-8 translation table. |
| `--dump-text <file>` | Record distinct displayed strings. |
| `--video-driver sdl\|gl\|auto` | Renderer (default `auto`). |
| `--shader <path.glslp>` | Load a specific GLSL preset. |
| `--shader-preset <name>` | Load `shaders/<name>.glslp`. |
| `--shader-auto` | Choose a preset from the game resolution. |
| `--scale-mode integer\|fit\|stretch` | GL presentation scaling (default `fit`). |
| `--aspect original\|4:3\|16:9\|W:H` | GL output aspect (default `original`). |
| `--render-preview <in.png> <preset> <out.png> [W H]` | Run a preset offline and save a PNG. |
| `--capture-dir <dir>` | Screenshot/capture output directory. |
| `--auto-capture <states>` | Auto-capture `title,select,gameplay,gameover,stage`. |
| `--capture-play-seconds <n>` | Auto-play time for gameplay capture (default 20). |
| `--capture-timeout <sec>` | Auto-capture timeout (default 90 s overall, 30 s game-over wait; setting it uses the value for both). |
| `--capture-force-gameover` | Force game over after the gameplay candidate/time so `gameover.png` is captured quickly. |
| `--capture-exit` | Exit after auto-capture/auto-clip finishes. |
| `--capture-shader` | Capture post-shader output where available. |
| `--capture-mute on\|off` | Mute speakers during capture (default `on`). |
| `--capture-audio on\|off` | Put game audio in the clip (default `on`). |
| `--gameplay-test <json>` | Run the gameplay test and write one JSON result. |
| `--gameplay-seconds <n>` | Gameplay test length (default 60). |
| `--gameplay-exit` | Exit when the gameplay test finishes. |
| `--ffmpeg <path>` | ffmpeg executable for F9/auto-clip. |
| `--auto-clip <seconds>` | Record a clip automatically. |
| `--auto-clip-gameplay` | Start the auto-clip in gameplay. |
| `--record-shader` | Record post-shader output. |
| `--extract-assets <pak\|dir\|zip> <outdir>` | Export images plus `assets.json`. |
| `--detect-build <pak\|dir\|zip>` | Analyse the mod and print a recommendation as JSON. |
| `--detect-build-batch <dir> <out.json>` | Scan loose paks, game folders and single-game zips below a folder. |
| `--auto-legacy` | Restore the old oldest-on-a-tie auto rule. |
| `--fullscreen` | Start fullscreen (`F11` / `Alt+Enter` toggles). |
| `--scale <n>` | Window size is `n` times the game resolution (default `2`). |
| `--gamma <n>` | OpenBOR gamma, `-255` ... `255` (default `0`). |
| `--no-analog` | The left stick does not move like the D-pad. |
| `--no-rumble` | Disable controller rumble. |
| `--save-dir <dir>` | Where `OpenBOR/` is written (default: next to the executable on Windows). |
| `--licenses` | Print the embedded `LICENSES.txt` notice/credits/dependency licence text and exit. |
| `-h`, `--help` | Usage. |
| `-v`, `--version` | Print `RomsetBOR 1.0 beta 4 - based on OpenBOR`. |

See [docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md) for the complete
option reference, `romsetbor.ini`, controller bindings, macros, screenshots,
video capture, translation, self-update and detection details,
[docs/macros.md](docs/macros.md) for the per-game move-macro file format and
[docs/savestates.md](docs/savestates.md) for save states, rewind, pak repair
and transforms. Game compatibility results are in
[docs/TESTED-GAMES.md](docs/TESTED-GAMES.md) (523 recorded games; 521 gameplay
passes, 294 passing all recorded tests).

## Build from source

Release builds are made with the repository Makefile and `build.sh`. The
Windows builds use **MSYS2 UCRT64** and link **SDL2 statically**, so the
executables need no `SDL2.dll`; a full libretro core is a single DLL with no
`libwinpthread-1.dll` dependency.

### Windows (MSYS2 UCRT64)

Install the toolchain (MSYS2 terminal):

```sh
pacman -S --needed base-devel mingw-w64-ucrt-x86_64-gcc git curl tar
```

From a Windows shell:

```bat
C:\msys64\usr\bin\bash.exe -lc "export PATH=/ucrt64/bin:/usr/bin:$PATH; cd /path/to/RomsetBOR; ./build.sh win-standalone"
```

`build.sh win-standalone` downloads SDL2 2.30.9 into `deps/sdl2-mingw` on the
first run (or pass an existing SDL2 MinGW directory as the second argument).
The same commands are available as `tools/build-release-main.sh` and
`tools/build-release-full.sh`.

```sh
# 7 main engines -> romsetbor.exe
./build.sh win-standalone

# all 43 engines -> romsetbor_full.exe
ENGINES_EXTRA=all TARGET_NAME=romsetbor_full ./build.sh win-standalone

# libretro cores
./build.sh win
ENGINES_EXTRA=all TARGET_NAME=romsetbor_full ./build.sh win
```

The static SDL2 configuration lives in `tools/sdl2-config-static`; the release
scripts export the UCRT64 toolchain and write logs to `logs/`.

### Linux x64 (BETA)

Build dependencies (Debian/Ubuntu):

```sh
sudo apt-get install build-essential libsdl2-dev libgl1-mesa-dev
# optional, only if linking system libraries with SYSTEM_ZLIB=1 etc.:
# libpng-dev libvorbis-dev libogg-dev zlib1g-dev
```

Build the 7 main engines standalone (bundled zlib/libpng/libogg/libvorbis/libvpx
are used by default):

```sh
make -j"$(nproc)" platform=unix ENGINES="3711 4153 6391 7555 7735 8025 8025_webm" standalone
# all 43 engines:
make -j"$(nproc)" platform=unix ENGINES_EXTRA=all TARGET_NAME=romsetbor_full standalone
```

The output binary is `romsetbor` (or `romsetbor_full`). The Linux build uses
the system SDL2 and OpenGL libraries and does not build the Windows updater.

The same command builds on ARM64 Linux and on GitHub's `ubuntu-24.04-arm`
runner. Libretro cores for Linux/macOS use the default make target
(`romsetbor_libretro.so` / `.dylib`); Android arm64 cross-compiles with NDK
clang via `make platform=android CC=<ndk>/aarch64-linux-android26-clang
OBJCOPY=<ndk>/llvm-objcopy OBJDUMP=<ndk>/llvm-objdump` (API 26, arm64-v8a).
The Windows libretro-only release zip is built locally with
`./tools/build-libretro-windows-release.sh`.

### macOS arm64 / x64 (BETA)

```sh
brew install sdl2
make -j"$(sysctl -n hw.ncpu)" platform=osx \
     SDL2_CONFIG="$(brew --prefix sdl2)/bin/sdl2-config" \
     ENGINES="3711 4153 6391 7555 7735 8025 8025_webm" standalone
```

`make platform=osx` builds for the host architecture (arm64 on Apple Silicon,
x86_64 on Intel). The macOS build is BETA and unsigned; see the macOS
install notes above.

### CI

`.github/workflows/release.yml` runs on published releases and
`workflow_dispatch`. It builds the Linux x64/ARM64 and macOS (arm64 and x64)
7-engine standalone packages and the Linux x64/ARM64 and macOS arm64/x64
libretro core zips, plus a best-effort Android arm64 libretro core. In normal
release mode it uploads them to the release and merges their SHA-256 hashes
into the release `SHA256SUMS.txt`. `workflow_dispatch` with
`mode=test-build` runs the same builds without uploading to (or modifying) any
release: every artifact is kept only as a workflow artifact for verification.
Linux ARM64, macOS x64 and Android jobs are best-effort (`continue-on-error`).
The Windows libretro zip is built locally and attached by hand as described in
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).

## Known limitations and BETA notes

* **Windows x64** is the primary tested release. **Linux x64** is CI-built and
  **BETA**. **macOS**, **Linux ARM64** (Raspberry Pi 64-bit / ARM64 handhelds)
  and **Android arm64** builds are CI-built, best-effort for ARM64/macOS x64/
  Android, and **untested**; use the right-click Open or `xattr` instructions
  above and see [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md) (all marked
  BETA/untested).
* **Self-update is Windows-only.** Linux and macOS builds compile it out and
  have no update menu, no `romsetbor-updater`, and no startup update check.
* **Video recording** on non-Windows BETA builds uses a raw-file fallback rather
  than the Windows ffmpeg pipe path; H.264/AAC clips are Windows-only BETA
  tooling.
* The 36 extra builds in `romsetbor_full` are **not blind fallbacks**:
  `engine=auto` may detect one for a matching mod, but if it fails to load,
  only the main builds are retried. Engine 6330 supports skip-intro/auto-start,
  direct cheats, unlock and start-as; the other extra builds do not provide
  direct cheats, unlock/start-as, translation, F1/F2 overlays or auto-capture.
  Detection and `--list-characters` work for every build.
* **Custom-engine containers are not supported**: games packaged with Enigma
  Virtual Box (`EVB` magic / `.enigma1`/`.enigma2` sections or embedded in a
  custom executable) or other non-PACK/SPAK containers are listed as
  **not supported (custom engine)**. The five known no-`.pak` titles are
  Downtown Nekketsu Monogatari Demo, FINAL DOUBLE DRAGON v2.2, New Double
  Dragon IV, Ninja Warriors Again RX and Power Rangers It's Morphin' Time.
* **Zero-byte `.pak` files are broken downloads**, not empty games; the six
  known placeholder `.pak` files from the incoming batch (Avengers Template 2,
  Demon Sluga 2021-10-09, FightForever — Demo 4.7 final, Mass Effect - Dark
  Corners of the Galaxy 0.5, Openbor Sailormoon 2022.06.24 and Shinobi III
  v0.5) cannot be loaded.
* **SPAK** is read-only and implemented natively only in 3711 and 4153.
  Unknown/encrypted containers are reported as unreadable; arbitrary paks are
  never decrypted.
* **ZIP games** must contain one game (one `.pak`/`.spk` or one `data/` tree,
  possibly in a wrapper folder). Only single-disk stored or deflated ZIPs are
  accepted; encrypted entries, symlinks, unsafe paths, ZIP64 markers, more
  than 8192 entries, files over 2 GiB or totals over 4 GiB are rejected.
  Extraction is cached under the writable save directory and stale partials
  and oldest caches are cleaned (4 GiB / 32 cache cap). **Unpacked folders**
  must contain `data/models.txt` (or be that `data` folder). Folder and ZIP
  content is read-only; writes still go only to the normal save directory.
* The **PAK offset shim** only accepts a validated, consistent base
  correction; the Knights Of Valour profile accepts its documented biased
  offsets. Other malformed pak tables are rejected rather than guessed.
* Final Fight LNS Ultimate still hits a 7735 script-compatibility error and
  8025 has no GIF loader for its loading background; the 6330 profile has a
  60-minute startup limit for the very large model cache. V04.3 and Napalm
  Hack reach gameplay on engine 6330; older/variant LNS releases can still
  fail on their own content.
* The libretro cores ship for Windows x64 (DLLs in the Windows zip and the
  separate locally built libretro zip) and as BETA CI-built Linux x64/ARM64,
  macOS arm64/x64 and best-effort Android arm64 packages. They report
  `savestate = false` and `cheats = false`; frontend save states and cheats are
  not implemented there (standalone save states/rewind are documented in
  [docs/savestates.md](docs/savestates.md)). Content must be loaded by full path.
  The non-Windows cores are untested by the release maintainer; see
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md). The Android core requires
  Android 8.0+ (API 26) arm64 and has no standalone APK.
* Translation is ASCII-transliterated into the engine's bitmap font. CJK and
  other glyphs outside that charset become `?`; use `--dump-text` to build a
  table from the exact displayed strings.
* GLSL presets do not implement true previous-frame feedback; presets that
  require it fall back or use the current-frame pass output. A preset that
  fails to compile logs the error and the renderer falls back to scaling.
* Auto-capture state detection is implemented for the 7 main builds and 6330.
* Video recording and auto-clip require an external `ffmpeg`; it is not part
  of the release zip. H.264 uses `libx264` where available and falls back to
  `libopenh264`.
* Physical controller testing, Select+Start hold, F1/F2 visual checks and
  translation tables depend on your hardware; the CI does not test a game or a
  physical controller. See [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md) for the
  complete per-game results and notes (523 games, 521 gameplay passes).

## Testing and feedback

Report bugs and BETA feedback through GitHub Issues:
<https://github.com/emperorgr/RomsetBOR/issues>. Please include the RomsetBOR
version (1.0 beta 4), platform, engine build if known, game name, steps to
reproduce and relevant log/output excerpts. Do not attach copyrighted game
paks.

## Credits and licence

* **OpenBOR** — OpenBOR Team / Senile Team; DCurrent and the OpenBOR
  contributors maintain the upstream engines at
  <https://github.com/DCurrent/openbor>. The engines remain under OpenBOR's
  BSD 3-clause licence and keep their original copyright notices.
* **FartsBOR** — zanac, <https://github.com/zanac/FartsBOR>. The multi-engine
  layer, the controller/gameplay/capture helpers and the original build and
  detection tooling started there.
* **RomsetBOR** — the Romset Studio release fork: 64-bit fixes, SPAK and pak
  compatibility, per-game profiles, gameplay test, self-update, release
  packaging and the RomsetBOR documentation.

See [CREDITS.md](CREDITS.md) for the full list and the third-party libraries
actually linked into the release. The full combined notice — OpenBOR /
FartsBOR / RomsetBOR BSD-3-Clause notices, the AnyBOR BSD-3-Clause notice and
bundled dependency licences — is in [LICENSES.txt](LICENSES.txt), embedded in
the binaries (`--licenses`) and copied to the writable save directory on first
run when missing or outdated. The OpenBOR BSD 3-clause licence is kept in
[LICENSE](LICENSE); [README-OpenBOR.md](README-OpenBOR.md) is the upstream
readme. See [CHANGES.md](CHANGES.md) for everything since the FartsBOR fork and
[RELEASE-NOTES-1.0-beta4.md](RELEASE-NOTES-1.0-beta4.md) for the 1.0 beta 4 release
summary.
