# RomsetBOR 1.0 beta 9

**RomsetBOR** is a multi-engine OpenBOR host: one program that carries several
official OpenBOR engine builds and starts each game with the build it was
designed for. The engine is chosen from a `[ob<build>]` file-name tag, from the
game's contents (`--detect-build`), or by hand (`--engine`). Version **1.0
beta 9** is the current public beta release of the fork (1.0 beta 5 was skipped).

RomsetBOR is a fork of **FartsBOR** and **OpenBOR**, made for **Romset Studio**
but fully usable standalone. Repository:
<https://github.com/emperorgr/RomsetBOR>.

RomsetBOR is an independent project and is not affiliated with or endorsed by
the OpenBOR Team, Senile Team or the FartsBOR author. The **1.0 beta 9** label is
the RomsetBOR release label; Romset Studio keeps its own version 1.0.0 and
every bundled engine keeps its own upstream build number.

## Downloads and install

Release assets are attached to the GitHub release and listed in
`SHA256SUMS.txt`:

* `RomsetBOR-1.0-beta9-win64.zip` — Windows x64 (supported), 9 main engines plus the 44-build
  full executable, libretro cores, updater, shaders and docs.
* `romsetbor-1.0-beta9-linux-x64.tar.gz` — Linux x64 **BETA, untested** standalone build
  with the 9 main engines.
* `romsetbor-1.0-beta9-linux-arm64.tar.gz` — Linux ARM64 **BETA, untested**
  standalone build (Raspberry Pi 64-bit / ARM64 handhelds).
* `romsetbor-1.0-beta9-macos-arm64.zip` (and `romsetbor-1.0-beta9-macos-x64.zip`
  when built) — macOS **BETA, untested** standalone builds with the 9 main engines.
* `romsetbor-1.0-beta9-libretro-linux-x64.zip`,
  `romsetbor-1.0-beta9-libretro-linux-arm64.zip`,
  `romsetbor-1.0-beta9-libretro-macos-arm64.zip`,
  `romsetbor-1.0-beta9-libretro-macos-x64.zip` — **BETA, untested** RetroArch
  cores (9 main engines) with `.info` files.
* `romsetbor-1.0-beta9-libretro-android-arm64.zip` — **BETA, untested,
  best-effort** RetroArch Android arm64 core (`romsetbor_libretro_android.so`,
  Android 8.0+) with `.info`; built when the Android CI job succeeds.
* `romsetbor-1.0-beta9-libretro-windows-x64.zip` — **BETA** Windows x64 (supplied host tested; real RetroArch untested on Windows)
  libretro-only package (`romsetbor_libretro.dll` + `.info`, plus the 44-engine
  `romsetbor_full_libretro.dll` + `.info`), built locally and attached to the
  release by hand; the same DLLs are also in `RomsetBOR-1.0-beta9-win64.zip`.

### Platform table

| Platform | Packages | Status |
|---|---|---|
| Windows x64 | `RomsetBOR-1.0-beta9-win64.zip`, `romsetbor-1.0-beta9-libretro-windows-x64.zip` (local) | **Supported** (standalone), **BETA** (libretro; supplied host tested on Windows) |
| Linux x64 | `romsetbor-1.0-beta9-linux-x64.tar.gz`, `romsetbor-1.0-beta9-libretro-linux-x64.zip` | **BETA** (CI-built; standalone untested, real RetroArch state test on Linux x64) |
| Linux ARM64 (Raspberry Pi 64-bit, ARM64 handhelds) | `romsetbor-1.0-beta9-linux-arm64.tar.gz`, `romsetbor-1.0-beta9-libretro-linux-arm64.zip` | **BETA, untested** (best-effort CI) |
| macOS arm64 / x64 | `romsetbor-1.0-beta9-macos-{arm64,x64}.zip`, `romsetbor-1.0-beta9-libretro-macos-{arm64,x64}.zip` | **BETA, untested**, unsigned (x64 best-effort CI) |
| Android arm64 (RetroArch) | `romsetbor-1.0-beta9-libretro-android-arm64.zip` | **BETA, untested**, best-effort CI, Android 8.0+ |
| RetroArch (Linux/macOS/Windows/Android) | matching `romsetbor-1.0-beta9-libretro-<platform>.zip` | **BETA** (real RetroArch tested on Linux x64 only; Windows DLLs already in Windows zip) |

Detailed install notes for Raspberry Pi, Linux handhelds, RetroArch and
Android are in [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md); all of those
platforms are marked **BETA/untested**.

### Windows x64 (supported)

1. Extract `RomsetBOR-1.0-beta9-win64.zip` to any folder. Keep `romsetbor.exe`,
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

   `romsetbor.exe` has the 9 main engines. `romsetbor_full.exe` has the same
   games plus 35 extra OpenBOR builds (44 total). `--list-engines` prints the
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
   tar -xzf romsetbor-1.0-beta9-linux-x64.tar.gz
   cd romsetbor-1.0-beta9-linux-x64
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
2. Extract `romsetbor-1.0-beta9-linux-arm64.tar.gz`, `chmod +x romsetbor` and
   run `./romsetbor --version`. Use `--save-dir ~/.romsetbor` (or a writable
   SD-card directory) on read-only/portable setups, and `--video-driver sdl`
   if OpenGL is unavailable.
3. On RetroArch/Lakka-style handheld images use the ARM64 libretro core
   package instead of the standalone binary.

This platform is **BETA and untested**; see
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md) for the full Raspberry Pi and
Linux handheld notes.

### RetroArch / libretro cores (BETA; real RetroArch tested on Linux x64 only)

`romsetbor_libretro.so` (Linux x64/ARM64), `romsetbor_libretro.dylib` (macOS
arm64/x64), `romsetbor_libretro.dll` (Windows x64) and
`romsetbor_libretro_android.so` (Android arm64) each come with
`romsetbor_libretro.info`. Put the core in RetroArch's `cores/` folder and the
`.info` file in RetroArch's `info/` folder (for Android keep the `_android.so`
name; build targets Android 8.0+ / API 26 arm64 only), then select **Load Core → RomsetBOR** and load a `.pak`,
unpacked game folder or single-game `.zip` by full path. On Windows the DLLs
are already inside `RomsetBOR-1.0-beta9-win64.zip`; the separate Windows
libretro zip is built locally with `tools/build-libretro-windows-release.sh`
and attached at release time with `tools/attach-release-asset.sh` (see
[docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md)). All libretro builds remain
**BETA and untested** on non-Windows platforms.

## Engines

| Executable / core | Engines |
|---|---|
| `romsetbor.exe`, `romsetbor_libretro.dll` | 9 main builds: **3711, 4153, 6330, 6330-LNS, 6391, 7555, 7735, 8025, 8025_webm** |
| `romsetbor_full.exe`, `romsetbor_full_libretro.dll` | **44 builds**: the same 9 plus 35 extra tagged builds (4432 ... 7530) |

* **3711** is the oldest build in both executables.
* **6330-LNS** is the engine changed by the Final Fight LNS team
  ([gonzalomvp/openbor](https://github.com/gonzalomvp/openbor), branch
  `v6330-fflns`, BSD 3-clause). `engine=auto` picks it for games that use its
  `selectcol` model command and are not tagged or logged as another build. Its
  select screen picks a character with Attack (Start also works under
  `--auto-start`). `--engine` or `engine=` still overrides the choice.
* **8025_webm** is build 8025 with WebM/VP8 video playback. Save states work
  during WebM video too (video resumes from the nearest earlier key frame).
* `engine=auto` scores every build in the executable by design detection. In
  `romsetbor_full` the 35 extra builds take part in that scoring, but they are
  never tried as a blind fallback: if the detected extra build cannot load the
  game, only the main builds are tried next. `--auto-legacy` restricts
  `engine=auto` to the main builds. Any build can be forced with
  `--engine <build>`, a `[ob<build>]` file-name tag, or the libretro core
  option.
* Each engine writes its settings, saves and logs below `OpenBOR/<engine>/`;
  saves are not portable between engine builds.

## What's new in 1.0 beta 9

Everything below was added after the FartsBOR fork; see
[CHANGES.md](CHANGES.md) for the full dated list and
[RELEASE-NOTES-1.0-beta9.md](RELEASE-NOTES-1.0-beta9.md) for the release summary.

### New in 1.0 beta 9

* The F1 menu has tabs (Game, Cheats, Moves, Controls, System), selectable
  colour themes and shader controls (standalone; shaders need the OpenGL video
  path).
* New cheats: unlimited ammo, infinite special gauge and **Give weapon**.
* A game database (`romsetbor_gamedb.txt` beside the program or core) helps
  pick the engine for known games.
* Many fixes from a code audit: saves and backups, save states, self-update,
  menu, video, shaders, detection, cheats, macros and loose-file game info.
* Windows libretro cores now open games and save in folders with non-English
  names.
* The split Final Fight LNS pak (`.pak` + `.pak.001`, v2.9.2 Arranged) loads,
  also in `--extract-info`.
* `--unlock-secrets` writes the unlocks of LNS games into the game's `.sav`
  file (an existing file is backed up first). Standalone programs only.
  Other games that lock playable characters by clear count get it too.
* `--saves-with-game` (standalone only, off by default) keeps a loose `.pak`
  game's saves, high scores, per-game settings, script saves and save states
  next to the pak using the pak's base name (`My Game.pak` -> `My Game.sav`,
  `My Game.hi`, ..., `My Game.state_slot_01.rbst`). Existing files from the
  normal `Saves` folder are copied on first use (never moved or deleted); a
  read-only game folder falls back to the normal `Saves` folder with one log
  line. `My Game.saveinfo` records the engine: changing engine backs up the
  old files as `<file>.<old engine>.bak` (never overwriting an existing
  `.bak`), updates the record, logs a line and shows a short notice. Shared
  settings, controls, logs, caches and captures stay where they are; folders,
  ZIP games and the libretro cores keep the normal behaviour, and capture /
  gameplay-test runs write nothing next to the game.
* Save states made with beta 8 or older do not load.

### New in 1.0 beta 8

* New engine `6330-LNS` for Final Fight LNS games, and `6330` is now also in
  the standard program.
* The 64-bit standalone programs can use up to 4 GiB for large games.
* Save states made with beta 7 or older do not load.

### New in 1.0 beta 7

* Big games load faster.
* Several crashes and freezes are fixed, including a crash at start when the
  save folder path is long.
* Battle Arena Toshinden Origin no longer stops with "Error loading level list".
* `8025` / `8025_webm` know the script functions `translate`,
  `loadtranslation` and `loadfont`.
* Game info files: reviewed move names survive `--extract-info`, and a renamed
  data folder is noticed.
* The gameplay test gets past more places where it used to stall.
* The updater never downloads a libretro zip or another platform's zip.

### New in 1.0 beta 6

* **Version / updater** ? release label **1.0 beta 6**, future tag
  `v1.0-beta6` (semver `1.0.0-beta.6`); the self-updater sees beta 6 as newer
  than beta 4.
* **Save states no longer overwrite each other between games** ? every game has
  its own ten save-state slots under `Saves/states/<name>-<key>/`. In the
  standalone program `.pak` slots are keyed by pak content, so a renamed or
  moved `.pak` keeps its slots; unpacked folders and ZIP games are keyed by
  their path instead (a moved folder starts empty). A state loads only with
  the same build and engine; RetroArch states are also tied to the game path
  and save folder. Save states from older versions do not load; in-game saves
  and high scores are kept.
* **Save states on all 44 engines** in `romsetbor_full.exe`, including the
  other 35 builds, and **during WebM videos** on `8025_webm` (video resumes
  from the nearest earlier key frame; rewind history is not recorded while a
  looping video plays).
* **Save states in the libretro cores (RetroArch)** on Windows x64 and Linux
  x64 only, all 9 engines in the standard core and all 44 in the full core.
  Put the core in RetroArch's `cores/` folder and the new `.info` file in
  RetroArch's `info/` folder. No rewind, run-ahead or netplay in RetroArch
  (and no frontend cheats). Real RetroArch was tested on
  Linux x64 only; the Windows x64 cores were tested with the supplied libretro
  host ? please report problems.
* **Known games recognised even when renamed** ? a tested pak is matched by
  its content (size and directory table, never the name); an explicit engine
  choice still wins. See [docs/known-games.md](docs/known-games.md).
* **Gamepad shortcuts** ? every function key can be used from a gamepad (hold
  Back and press a button; the default table is in
  [docs/gamepad-shortcuts.md](docs/gamepad-shortcuts.md)); remap them in F1 >
  Gamepad shortcuts or `pad_*` keys. The F1 menu can be driven with a pad.
* **Fast-forward** ? hold Tab or the pad shortcut for 2x/4x/8x speed, with an
  on-screen indicator (`--fast-forward-speed`, `--fast-forward-toggle`).
* **Move list** ? the F1 menu has a scrollable Move list page from the game's
  extracted info (`--extract-info` / gameinfo files), plus named macro labels.
* **Real gameplay capture** ? strict real-fight detection and auto-play for
  `--auto-capture` / `--auto-clip-gameplay`, with a `capture.json` reason.
* **Faster start of big paks** ? the known-game table and lazy content hashing
  start a recognised large pak (for example Final Fight LNS V04.3) in about a
  quarter of the previous wait when its engine is known.
* **Paks over 2 GB** ? 64-bit file metadata and PAK32 offsets handle large
  paks, and names with special characters (Unicode/accents/emoji) work for
  paks, folders, ZIPs and save-state folders.
* **Save-state question** ? only needed when an engine cannot save states;
  all 44 builds support save states today, so it normally does not appear
  (the F1 option and logic remain for engines without state support).

### Also in 1.0 beta 4

* **New platforms (BETA, untested)** — Linux ARM64 standalone and libretro cores
  for Linux x64, Linux ARM64, macOS arm64/x64, Android arm64 and Windows x64;
  see [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md).
* **Loose folders, ZIP games and licence file** — unpacked game folders
  (a folder with `data/models.txt`, or its `data` folder) and single-game
  `.zip` files (one `.pak` inside or one `data/` tree) work in the standalone
  program and libretro cores for the 9 main engines and all shared-code extra
  builds. Game folders stay read-only; ZIPs are extracted to a hash-keyed,
  size-capped private cache under `<save dir>/OpenBOR/zipcache/`, never next
  to the zip. Detection accepts folder/zip content, file-name tags and
  adjacent executable build tags. `LICENSES.txt` is written to the writable
  save dir on first run when missing/outdated and embedded in the binaries
  (`--licenses` prints it). Save-state heap sizing was reviewed; per-game
  learned peak-heap sizing was skipped because the current snapshots size to
  the live arena (not a fixed peak-derived capacity), so it would not reduce
  memory or save-state size without changing heap semantics.
* **Save states, rewind and pak preparation** — 10 save-state slots per game in
  every build with F5 save, F6 next slot, F7 load and F1 menu entries;
  optional OFF-by-default hold-to-rewind history (`--rewind`, hold Backspace);
  in-memory damaged-PACK signature repair; optional `<game>.pak.ini`
  header/byte-range/word-swap transforms; `.anybor` and `engine=` detection
  hints plus UTF-16LE build-tag and bounded multi-executable scanning. Save
  states load only with the same build; standalone `.pak` slots follow pak
  content (renamed/moved paks keep slots), folders/ZIPs use their path, and
  RetroArch states are tied to the game path and save folder; on `8025_webm`
  they also work while WebM video plays (video resumes
  from the nearest earlier key frame; rewind history is not recorded during a
  looping video). In the libretro cores save states are limited to Windows x64
  and Linux x86_64, with no rewind, run-ahead or netplay. See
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
* **Version / updater / tested games** ? release label **1.0 beta 4**, tag
  `v1.0-beta4` (semver `1.0.0-beta.4`); see
  [docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).

### Engine choice, builds and detection

* **Multi-engine selection and 44 builds** — 9 main engines in `romsetbor.exe`
  and 44 in `romsetbor_full.exe`; automatic scoring from mod contents, `[ob<build>]`
  file-name tags, explicit `--engine`, `--list-engines`, and `--detect-build` /
  `--detect-build-batch` vocabulary detection with confidence scores.
* **Engine 6330 support** — used by Final Fight LNS V04.3 and Napalm Hack:
  deferred `load` model cache, 64-bit PAK32 reader, large-PAK header index,
  startup lifecycle logs, skip-intro/auto-start, and ported direct cheats,
  unlock-secrets and start-as hooks.
* **Designed-build detection** — command/menu/script vocabularies generated
  from engine sources, hints from logs/exe names/file-name tags, newest-on-tie
  auto rule and `--auto-legacy` for the old rule. Complete 3–5 digit `Build N`
  hints are routed with AnyBOR-style ranges and engine aliases (`6391–6412` → `6391`,
  `7531–7533` → `7530`, `7556` → `7555`, source aliases such as `6390` → `6391`),
  and builds newer than the bundled history fall back to the newest engine.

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

* **In-game cheat menus**: all 9 main engines include **Infinite Ammo** in
  their own Cheats menu/options alongside lives, credits and health (7555+:
  Cheat Options; 3711/4153: Cheat Options). `--allow-cheats` exposes the menu
  when a mod disables it. The same ammo state is controlled by
  `--cheat-ammo` / `cheat_ammo=on` below.
* **Direct cheats** — `--cheat-lives`, `--cheat-credits` (high-water mark so
  credits never drop below the level-set maximum), `--cheat-health`,
  `--cheat-onehit`, `--cheat-ammo` (player weapons keep their ammo),
  `--unlock-secrets`, `--start-as <character>` and
  `--allow-cheats`; implemented for the 9 main builds.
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
  plays stage 1 with a play-like input pattern, and passes only after a
  strict real fight: a playable stage (not title/menu/select/intro/world-map/
  tutorial built as a level), controllable player that actually responded to
  input, visible HUD/life bar, and a visible live enemy on screen sustained for
  a second. The result reports loads / reaches level / real fight separately,
  adds `time_to_first_fight_ms`, flags training/tutorial-only separately, and
  detects black/frozen screens, menu returns, early game over, engine exit and
  frame hangs.
* **Fast-forward button** — hold `Tab` (default; `--fast-forward-key`, or a
  `fast_forward=` gamepad/button binding per player in
  `romsetbor_controls.ini`) to run at 2x/4x/8x speed (default 4x; select in
  the F1 options menu or `--fast-forward-speed`), optionally toggle with
  `--fast-forward-toggle`. Audio is muted and a `>> Nx` double-triangle
  indicator shows while active; works in menus, cutscenes and gameplay and has
  no effect when not pressed. Disabled by default in capture, recording,
  gameplay-test, attract, replay and netplay modes unless
  `--fast-forward-allow-automation` is given. Libretro cores respect the
  frontend's own fast-forward (RetroArch) and expose `openbor_fast_forward*`
  options (`disabled` by default).
* **Controls INI and quick exit** — `romsetbor_controls.ini` maps players 1-4
  by GUID, deadzone, raw joystick buttons/axes/hats, macros and keyboard. The
  Exit-game combo defaults to **Select+Start** (held 2 s) and is active with
  `--quick-exit`; Esc remains an independent close shortcut.
* **F1/F2 overlays** — F1 pauses and shows the options/move-list menu (player
  1-4 switch, fast-forward 2x/4x/8x speed, Windows self-update entries), F2
  toggles the last-input strip. Move lists are implemented for the 7 main
  builds.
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
* **Captures and video snap** — F12 screenshots, real gameplay capture with
  `--auto-capture title,select,gameplay,gameover,stage` and scored PNGs plus
  per-slot accepted/failure reasons in `capture.json`, `--capture-max-seconds`,
  `--capture-timeout`, `--capture-force-gameover`, capture-only invincibility
  and no game/hiscore/save writes, F9/`--auto-clip [seconds]` /
  `--auto-clip-gameplay` (starts only in real gameplay and stops before game
  over) through external ffmpeg, `--capture-mute on|off`, `--capture-audio
  on|off`, `--capture-shader` and saving screenshots together with a finished
  clip; see [docs/real-gameplay-capture.md](docs/real-gameplay-capture.md).
  Video recording and auto-clip require an external `ffmpeg` (not bundled); on
  non-Windows BETA builds frame capture uses the raw-file fallback.
* **Translation** — `--translation` UTF-8 table, `--dump-text` string capture,
  ASCII transliteration into the engine bitmap font.
* **Asset extraction** — `--extract-assets <pak|dir|zip> <outdir>` exports
  images and `assets.json` read-only.
* **Game info extraction** — `--extract-info` / `--extract-info-all` writes
  per-game `<cache_key>.info.json` (pak characters + `com` moves, `_Data`
  text/OCR move names, controls, notes, images) read-only; the standalone
  F1 menu has a scrollable **Move list** page (`user.json` > `info.json` >
  pak fallback) and macro labels use the named moves. See
  [docs/gameinfo.md](docs/gameinfo.md).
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
config are never modified. Save states (F5/F7) from this version will not load
after updating. In-game saves and high scores are kept. The menu is
hidden/disabled when launched by Romset Studio (`ROMSET_STUDIO_LAUNCH=1` or
`--studio-launch`). **Self-update is Windows-only**: Linux and macOS BETA
builds compile it out and have no update menu or updater helper.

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
| `--fast-forward-key <key>` | Fast-forward key (default `Tab`, `none` disables; alias `--ff-key`). |
| `--fast-forward-speed <2\|4\|8>` | Fast-forward multiplier (default `4`; alias `--ff-speed`). |
| `--fast-forward-toggle` | Fast-forward toggles instead of holding (alias `--ff-toggle`). |
| `--fast-forward-allow-automation` | Allow fast-forward during capture/recording/gameplay-test/attract/replay/netplay (aliases `--ff-allow-automation`, `--allow-fast-forward`). |
| `--netplay`, `--attract`, `--replay` | Non-interactive mode guards (diagnostic); fast-forward is disabled while active. |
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
| `--cheat-lives` | Keep lives at the highest value seen (main builds). |
| `--cheat-credits` | Keep credits at the level-set maximum (main builds). |
| `--cheat-health` | Keep player health at the model maximum (main builds). |
| `--cheat-onehit` | Enemies stay at 1 HP, so the first hit kills (main builds). |
| `--cheat-ammo` | Player-held guns/projectile weapons never lose ammo or drop when empty (main builds). |
| `--unlock-secrets` | Make secret/hidden playable models selectable (main builds). |
| `--saves-with-game` | Keep a loose `.pak` game's saves, scores, per-game config, script saves and save states next to the pak (`My Game.sav`, `My Game.hi`, ..., `My Game.state_slot_01.rbst`). Off by default, standalone only; copies existing normal `Saves` files on first use, falls back if the folder is read-only, records the engine in `My Game.saveinfo` and backs up on engine change. Folders, ZIPs and libretro cores are unchanged. |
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
| `--capture-play-seconds <n>` | Compatibility auto-play/game-over timing (default 20). |
| `--capture-timeout <sec>` | Explicit total auto-capture timeout (also sets the game-over wait); default follows `--capture-max-seconds`. |
| `--capture-max-seconds <n>` | Hard cap for auto-play/capture until the fight (default 180). |
| `--capture-force-gameover` | Force game over after the gameplay shot (and after any video snap) so `gameover.png` is captured quickly. |
| `--capture-exit` | Exit after auto-capture/auto-clip finishes. |
| `--capture-shader` | Capture post-shader output where available. |
| `--capture-mute on\|off` | Mute speakers during capture (default `on`). |
| `--capture-audio on\|off` | Put game audio in the clip (default `on`). |
| `--gameplay-test <json>` | Run the gameplay test (strict real fight: playable level, input response, HUD, visible enemy) and write one JSON result. |
| `--gameplay-seconds <n>` | Gameplay test length (default 60). |
| `--gameplay-exit` | Exit when the gameplay test finishes. |
| `--gameplay-stop-after-fight <sec>` | Finish early after a sustained real fight has lasted this many seconds total (0 = immediately). |
| `--ffmpeg <path>` | ffmpeg executable for F9/auto-clip. |
| `--auto-clip <seconds>` | Record a clip automatically. |
| `--auto-clip-gameplay` | Start the auto-clip in gameplay. |
| `--record-shader` | Record post-shader output. |
| `--extract-assets <pak\|dir\|zip> <outdir>` | Export images plus `assets.json`. |
| `--extract-info <pak\|dir> --out <dir> [--data-dir <dir>]` | Write `<cache_key>.info.json` (see [docs/gameinfo.md](docs/gameinfo.md)). |
| `--extract-info-all --library <OpenBor root> --out <dir>` | Extract every root `.pak`, JSON progress lines on stdout. |
| `--gameinfo-dir <dir>` | Game-info directory for the F1 Move list page and macro labels. |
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
| `-v`, `--version` | Print `RomsetBOR 1.0 beta 9 - based on OpenBOR`. |

See [docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md) for the complete
option reference, `romsetbor.ini`, controller bindings, macros, screenshots,
video capture, translation, self-update and detection details,
[docs/macros.md](docs/macros.md) for the per-game move-macro file format and
[docs/savestates.md](docs/savestates.md) for save states, rewind, pak repair
and transforms. Game compatibility results are in
[docs/TESTED-GAMES.md](docs/TESTED-GAMES.md); see its summary for the current
results.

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
# 9 main engines -> romsetbor.exe
./build.sh win-standalone

# all 44 engines -> romsetbor_full.exe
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

Build the 9 main engines standalone (bundled zlib/libpng/libogg/libvorbis/libvpx
are used by default):

```sh
make -j"$(nproc)" platform=unix ENGINES="3711 4153 6330 6330_lns 6391 7555 7735 8025 8025_webm" standalone
# all 44 engines:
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
     ENGINES="3711 4153 6330 6330_lns 6391 7555 7735 8025 8025_webm" standalone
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
  macOS arm64/x64 and best-effort Android arm64 packages. RetroArch save states work on Windows x64 and Linux x86_64 (not on ARM, macOS
  or Android), with no rewind, run-ahead, netplay or frontend cheats; in the
  libretro cores a state is tied to the same core build, game path and save
  folder (see
  [docs/savestates.md](docs/savestates.md)). Content must be loaded by full path.
  The non-Windows cores are BETA; real RetroArch was tested on Linux x64 only (see
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md)). The Android core requires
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
  complete per-game results and notes (see docs/TESTED-GAMES.md).

## Testing and feedback

Report bugs and BETA feedback through GitHub Issues:
<https://github.com/emperorgr/RomsetBOR/issues>. Please include the RomsetBOR
version (1.0 beta 9), platform, engine build if known, game name, steps to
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
[RELEASE-NOTES-1.0-beta9.md](RELEASE-NOTES-1.0-beta9.md) for the 1.0 beta 9 release
summary.
