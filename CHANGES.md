# Changes in RomsetBOR

Everything below happened after the FartsBOR fork, newest first within each
group.

## RomsetBOR 1.0 beta 4 (2026-12-20)

* **Loose folders and single-game ZIPs**: unpacked game folders (containing
  `data/models.txt`, or the `data` folder itself) and single-game `.zip`
  archives work wherever a `.pak` is accepted, in the standalone program and
  libretro cores for the 7 main engines and the 43-build full core. Game
  folders and ZIPs stay read-only; ZIPs extract to a hash-keyed, size-capped
  cache under the writable save directory.
* **LICENSES.txt and `--licenses`**: the combined OpenBOR / FartsBOR /
  RomsetBOR / AnyBOR notice and bundled-dependency licences are embedded in
  all executables and libretro cores, written to the writable save directory
  on first run when missing or outdated, and printed exactly by `--licenses`.
* **Memory sizing decision**: save-state snapshots size to the live arena heap
  length and rewind uses page-shared dynamic snapshots capped at 192 MiB.
  Per-game learned peak-heap sizing was deliberately skipped because it would
  not reduce memory or save-state size without changing heap/restore
  semantics; see the note in `docs/savestates.md`.
* **New platforms (all BETA, untested)**: Linux ARM64 standalone; libretro
  cores for Linux x64, Linux ARM64, macOS arm64, macOS x64, Android arm64 and
  Windows x64; detailed install notes in
  [docs/BETA-PLATFORMS.md](docs/BETA-PLATFORMS.md). Windows x64 standalone
  remains the primary tested release.
* **Version / updater**: release label **1.0 beta 4**, tag `v1.0-beta4`
  (semver `1.0.0-beta.4`); the self-updater ranks beta 4 newer than beta 3.
* **Builds / release**: rebuilt all 7 main + 36 extra engines (43 builds), both
  standalone executables, both libretro DLLs and `romsetbor-updater.exe` with
  zero warnings; Windows standalone and local Windows libretro release zips
  rebuilt and smoke-tested (folder game, ZIP game, pak + save/load).

## RomsetBOR 1.0 beta 4 — Phase B: more platforms via CI, libretro cores (2026-12-20)

* **CI platforms (BETA/untested)**: `.github/workflows/release.yml` now also
  builds a Linux ARM64 standalone package (`romsetbor-1.0-beta4-linux-arm64.tar.gz`,
  `ubuntu-24.04-arm`, best-effort) and libretro core packages for Linux x64,
  Linux ARM64, macOS arm64 and macOS x64 (`romsetbor_libretro.so`/`.dylib` +
  `romsetbor_libretro.info` → `romsetbor-1.0-beta4-libretro-<platform>.zip`).
  Linux ARM64, macOS x64 and Android jobs are best-effort
  (`continue-on-error`); release uploads still merge all produced packages
  into the release `SHA256SUMS.txt`.
* **Test-build mode**: `workflow_dispatch` gained `mode: release | test-build`
  (`release` remains the default; `tag` is no longer required for
  `test-build`). `test-build` runs all builds and keeps them only as workflow
  artifacts; the publish/upload job is skipped, so no release is created or
  modified. Normal release behaviour is unchanged.
* **Android best-effort libretro core**: new `platform=android` Makefile target
  cross-compiles the 7-engine core with Android NDK r28c for arm64-v8a / API 26
  (Android 8.0+), linked with 16 KiB page alignment, producing
  `romsetbor_libretro_android.so` packaged as
  `romsetbor-1.0-beta4-libretro-android-arm64.zip` (with `.info`). No standalone
  Android app/APK or 32-bit/x86_64 ABI is built; the core has not been run on a
  device and the CI job is best-effort.
* **Windows libretro-only zip (local)**: added
  `tools/build-libretro-windows-release.sh` to build and package
  `romsetbor-1.0-beta4-libretro-windows-x64.zip` (main + full DLLs and `.info`
  files) locally with MSYS2 UCRT64, and `tools/attach-release-asset.sh` to
  attach it to an existing release and merge its SHA-256 into the release
  `SHA256SUMS.txt`. It is not created by CI because the DLLs already ship in
  the Windows standalone zip.
* **Docs**: added the README platform table and
  `docs/BETA-PLATFORMS.md` with Raspberry Pi (64-bit), Linux handheld,
  RetroArch/libretro (Linux/macOS/Windows/Android) install notes, all marked
  **BETA/untested**, plus Android limitations and local build instructions.

## RomsetBOR 1.0 beta 4 — Phase A: loose folders, ZIP games, licence file (2026-12-20)

* **Unpacked game folders (standalone + libretro)**:
  * A folder containing `data/models.txt` — or its `data` folder itself — is
    accepted as content everywhere a `.pak` is accepted, for all 7 main
    engines and the 43-build full executable/libretro core (shared engine
    path resolver + `isRawData` patch in every engine build).
  * Engine loose-file lookups resolve against the game root
    (`common/fb_game_path.h`, static `libretro_resolve_game_path()` wrapper in
    every engine's `libretroport.h`; 8025's existing resolver now recognises an
    unpacked game root directly). No process `chdir` is used and the game
    folder is strictly read-only; settings, saves, logs, screenshots, prepared
    pak copies, zip cache and save states stay under the normal writable
    `OpenBOR/` directories.
  * Save-state content identity for folders is a deterministic 64-bit FNV-1a
    hash over the sorted relative paths and bytes of all game files; `.pak`
    identity is unchanged, so existing pak save states remain compatible.
* **Single-game ZIP games**:
  * New `common/fb_content.c` accepts a `.zip` containing one `.pak`/`.spk`
    (optionally under a wrapper folder) or one `data/` tree (root or wrapper
    folder). Stored and raw-deflated entries are extracted with the bundled
    zlib into `<save dir>/OpenBOR/zipcache/<16-hex-FNV64-hash>/`, staged as
    `<hash>.partial-<pid>` and published with a `.complete` marker. Never
    writes next to the zip or touches the archive.
  * Hardened ZIP reader: central-directory parsing, CRC32 and size checks,
    path-traversal/DOS-device/absolute/ADS rejection, duplicate-path
    rejection, symlink rejection, encrypted/ZIP64/unsupported-method refusal,
    limits of 8192 entries, 2 GiB/file, 4 GiB total and compression-ratio cap;
    stale partials removed and oldest caches cleaned to 32 dirs / 4 GiB.
  * ZIP content also works for `--detect-build`, `--detect-build-batch`,
    `--list-characters` and `--extract-assets`.
* **Detection/launch for folder and ZIP content**:
  * Core engine selection uses the resolved content path with separate outer
    hints (original folder/zip path for name tags and sibling exe build tags)
    and content-side hints (executable build tags inside unpacked folders or
    extracted ZIP trees); `[ob<build>]` tags are checked on the original input
    and resolved content. New `ob_detect_analyze_hints()` /
    `ob_detect_version_hints()` APIs keep existing detection callers intact.
  * `--detect-build-batch` scans `.zip` files too and reports `zip_count`.
  * Libretro `valid_extensions` / `.info` files advertise `pak|zip`.
* **Licence file and `--licenses`**:
  * Added repository-root `LICENSES.txt` combining the OpenBOR / FartsBOR /
    RomsetBOR BSD-3-Clause notice (LICENSE), credits/project notices
    (CREDITS.md), AnyBOR's own BSD-3-Clause licence notice (no engine 3400
    terms), bundled dependency licences (SDL2, libpng, zlib, libogg,
    libvorbis, libvpx, libretro-common/libretro.h, libco, stb_image/
    stb_image_write, MinGW-w64 runtime) and bundled shader notices.
  * The text is embedded in all executables and libretro cores
    (`common/fb_licenses.c` + generated `common/fb_licenses_text.h` from
    `tools/gen_licenses_header.py`). `--licenses` prints the exact embedded
    bytes and exits.
  * On first run (or when missing/outdated) RomsetBOR writes
    `<save dir>/LICENSES.txt` atomically; an identical existing file is left
    untouched. This happens in standalone and libretro paths.
* **Memory sizing**: reviewed the save-state heap/peak handling. Snapshots
  size to the current arena heap length (no fixed peak-derived capacity) and
  rewind uses dynamic page-shared snapshots capped at 192 MiB. Learned
  per-game peak-heap sizing would not reduce memory or save-state size without
  changing heap/restore semantics, so it was skipped; see the note in
  `docs/savestates.md`.
* **Docs**: README, `docs/ROMSETBOR_OPTIONS.md`, `docs/savestates.md`,
  `LICENSES.txt`, `CHANGES.md` updated.
* **Tests** (hidden desktop, `SDL_AUDIODRIVER=dummy`, keep-awake; logs in
  private test logs):
  * Clean 7-engine and 43-engine standalone + both libretro DLL builds with
    MSYS2 UCRT64 (`build_clean_*.log`, final incremental `build_final_*.log`):
    **0 warnings/errors**; `--list-engines` prints 7 / 43.
  * Test folder games unpacked from copies of 3 library paks (Golden Axe Myth
    4153, Balance Of Power 3711, Pafman Demo 7735 including its `data` folder
    input) and a wrapper-folder data ZIP (Balance Of Power 3711; plus a
    `.pak`-inside ZIP on 3711): **Gameplay OK** on 4153/3711/7735; folder game
    **Gameplay OK** on all 7 main engines (6391, 7555, 8025, 8025_webm also)
    and extra 6330; 4453 loaded the folder (gameplay-test options unavailable
    on that extra). Game folders and the zip directory stayed unchanged
    (manifest/no-write checks); ZIP cache stayed under the save dir.
  * Folder-game save state: F5 save/load after restart on Golden Axe Myth
    4153 folder (`state_slot_01.rbst`, matching frame hash and 14 entities);
    game folder untouched.
  * Detection: folder/zip `[ob<build>]` name tags (6391/7555), adjacent
    executable build tags inside folder and extracted ZIP (4153), folder data
    input, unsafe-traversal/multi-game ZIP rejection, `--detect-build-batch`
    folders+zips, `--list-characters` folder/zip, libretro main/full cores
    loading folder and ZIP (frontend 600/900 frames, unload OK).
  * Macros smoke on Avengers Template 2 (8025, 69 triggers / 9 specials);
    capture gameplay PNG + `capture.json`; 15-game library pak regression on repo
    and installed binaries **15/15 Gameplay OK** (including 7 main engines).
  * `--licenses` exact-byte match with `LICENSES.txt` in both executables;
    save-dir write/outdated-update/no-rewrite-when-current verified.
  * Installed to the Romset Studio emulator's `romsetbor` folder with
    backups of replaced files in `backups\phase_a_20261220\`; installed
    folder/ZIP gameplay OK and 15/15 regression pass.

FartsBOR's first release was 2026-12-07; RomsetBOR's release labels are
**1.0 beta** (2026-12-14), **1.0 beta 2** (2026-12-19),
**1.0 beta 3** (2026-12-19) and **1.0 beta 4** (2026-12-20). The bundled
OpenBOR engines keep their own upstream build numbers.

## RomsetBOR 1.0 beta 3 (2026-12-19)

* **Save states, rewind, pak repair and detection hints (AnyBOR ideas)**:
  * 10 save-state slots per main engine (3711 4153 6391 7555 7735 8025
    8025_webm, plus full-build 6330): F5 save, F6 next slot, F7 load, F1
    menu entries; state files live in the active engine's writable Saves dir as
    state_slot_NN.rbst, record format version + engine id + original pak
    hash/size, and refuse mismatched loads with an on-screen/log message.
  * Rewind is OFF by default; --rewind / rewind=on / F1 option enables an
    in-memory ~3 s page-shared history; hold Backspace (--rewind-key) to
    rewind and release to resume.
  * Optional per-game <game>.pak.ini header/byte-range/word-swap transforms
    and in-memory damaged-PACK signature repair on a validated directory with
    GIF/PNG anchors (private cache copy under OpenBOR/pakcache/; source pak
    untouched). Optional engine=/.anybor hints, UTF-16LE executable build
    tags and bounded multi-executable scanning added to detection.
  * Docs in docs/savestates.md and docs/ROMSETBOR_OPTIONS.md; AnyBOR
    (retrodiv, BSD-3-Clause) credited in CREDITS.md. Verified mid-level
    save/load (same process and after
    restarting the engine) on 5+ games across engines, rewind on 2 games, pak
    repair/transforms on corrupted/transformed copies, 15-game regression,
    macros/capture/auto-start smoke, and 0-warning main/full standalone and
    libretro DLL builds; installed with backup.
* **Auto-capture stage and game-over fixes (`--capture-timeout`, `--capture-force-gameover`)**:
  * Short stage/mode menus (about 61 frames on A Tale Of Vengeance) were
    dismissed by the bot's Start tap before five stability offers could pass.
    Auto-capture now holds Start/confirm for `stage` (and Start/A for
    `gameover`, which closes on any button) until the state candidate is
    collected, keeps the first stage/game-over candidate, and stage screens need
    3 stable offers instead of 5. During `stage` the held input resumes right
    after the picture is saved, so short menus still advance to select/gameplay.
    Dark game-over screens with bright text are accepted (blank/fade frames are
    still rejected).
  * Custom level-based stage/mode menus in a MENU/TITLE set are now reported as
    `stage` when their level file or branch is named `menu` or `sel`; levels
    named `title` remain `title` (custom title screens are unchanged). State
    detection applies to all 7 main builds and 6330.
  * `--capture-force-gameover` (config `capture_force_gameover`) asks the engine
    to force a game over once the gameplay candidate is collected (or the
    gameplay capture time elapses), clearing lives/credits and killing the
    players. Newer engines (6330/6391/7555/7735/8025/8025_webm) use their native
    `level->force_gameover` path; 3711/4153 clear/kill/end the level directly.
    The capture state and game-over stability window are reset for the
    transition.
  * `--capture-timeout <sec>` (config `capture_timeout`) makes the auto-capture
    timeout configurable; defaults stay 90 s total and 30 s game-over wait,
    while an explicit value applies to both. Timeout/game-over messages report
    the configured seconds. Capture docs/options updated for Romset Studio.
  * Built main/full standalones, both libretro DLLs and updater with 0 warnings;
    capture tests verified stage/gameover/timeout and 15-game gameplay
    regression without the new flags; installed with backup.
* **Knights and Dragons - The Endless Quest v3.3 failed on engine 3711; engine 3711 remap and level limits fixed**:
  the library folder had a `NotTested` cache entry and its bundled `OpenBOR.exe`
  (build 3842) made `auto_engine_for` pick 3711 from the build hint even though
  detection recommended 4153. Engine 3711 aborted in `load_cached_model` at
  `data/chars/elf/elf2.txt:39` with `Failed to create colourmap. Image Used
  Twice!` because the model repeats `remap data/chars/elf/alter04.gif
  data/chars/elf/alter04.gif` (3711's `if(!errorVal)` fatal branch also made
  every colourmap error fatal). Engine 3711 now warns and skips a failed remap
  with the same palette fallback as 4153. The other fixed-size level limits in
  3711 (layers, panels/panel order, holes, spawns and palettes) now also warn
  once per level and skip extras instead of aborting `load_level`; models,
  sprites, animations and frames are dynamically allocated and text objects are
  bounds-checked. Verified with manual title -> Start -> Choose Mode -> Game
  Mode -> Player Select -> first stage (`intro01.txt`) on both 3711 and 4153,
  and 40 s `Gameplay OK` on all 7 main engines for both the folder `KDEQ.pak`
  and root pak (chosen verified engine 4153; 3711 logs 3 remap warnings per
  model load and scores 805 vs 166). The folder's manual engine choice (4153)
  and all user marks were preserved.
  * **All 15 unverified/`NotTested` library entries verified**: 40 s gameplay
    tests on all 7 main engines (plus the recommended extra 7142 for the three
    games that recommend it). All 15 now have a verified passing engine in the
    compatibility cache: Legend of Korr 6391; Legend of The Double Dragon BBE
    8025; Return of The Double Dragon 4153; Legend of The Double Dragon CE 8025;
    Justice League United 8025; TMNT Recolored and Extended 4153 (3711 also
    passes, 354); Knights and Dragons 4153 (3711 also passes, 805); Final Fight
    and Cadillacs 4153; Megaboy Adventures 4153; Dungeon Fighter B.O.R. 4153;
    Sonic Adventure Revolution V14 6391; Masters of the Universe Eternian
    Battle 6391; Demon Sluga 2021-10-09 3711 (passes 3711 with log score 7);
    Real Bout Pro Wrestling 8025; Final Blow Beta v1.0 8025. Other games that
    fail on 3711 (Final Fight and Cadillacs, Megaboy, Sonic, MOTU, Real Bout,
    Final Blow) are not 3711-chosen and now start on a verified newer engine.
    Cache backed up (`RomsetStudio.openborcompat.before_knd_1219`), 544 records
    kept, 48 user marks/manual fields unchanged; both bundled
    `RomsetStudio.testresults.json` DBs and `docs/TESTED-GAMES.md` regenerated.
  * Built main/full standalones, both libretro DLLs and updater with 0 warnings;
    15-game regression 15/15; installed with backup.
* **Legacy layout constants (engines 7530/7555/7735)**: `openborconstant()`
  maps the legacy layout constants (`PLAYER_MIN_Z`, `PLAYER_MAX_Z`,
  `MAX_WALL_HEIGHT`, `FRONTPANEL_Z`, `HOLE_Z`, `SHADOW_Z`, `NEONPANEL_Z`,
  `SCREENPANEL_Z`, `PANEL_Z`, `MIRROR_Z`, `TYPE_MAX`) in 7530, 7555 and 7735
  as 8025 and older builds already did; **Mortal Kombat - The Chosen One
  v0.6.3** reaches `Gameplay OK` on 7735 (as well as 8025) and the 10-game
  7735 regression passes.
* **Classic Fantasy Advanced Alpha fails on engine 3711 after character select**:
  the first level (`data/levels/town0.txt`) has 44 walls but engine 3711 had
  the fixed `LEVEL_MAX_WALLS` limit of 40 and aborted with
  `load_level ... Too many walls in level (check LEVEL_MAX_WALLS)!`; later
  levels use up to 196 walls. Engine 3711's limit is now 256, and walls beyond
  the limit are skipped with one warning per level instead of failing the
  load (levels with up to 40 walls are unchanged). Verified by the manual
  title -> Start -> select path for all 7 characters and 2 players on 3711
  (all reach `Level Loaded: data/levels/town0.txt`), plus a 40 s auto-start
  gameplay test (`Gameplay OK`) and the 15-game regression (15/15).
* **Move macros (one button = special move)**:
  * New read-only per-game file `<game>.macros.json` next to the pak, or
    `--macros <file>` override; entries choose trigger (physical gamepad
    button/combo or `key:<name>` in standalone), player 1-4, optional
    case-insensitive character model, and a sequence of OpenBOR tokens
    (`U D F B UF UB DF DB`, `A A2 A3 A4 J S SP`, `+` chords, `-` neutral) with
    optional per-step `delay`/`hold` frames. Bad JSON/entries warn and skip;
    the macro file is never modified; no file leaves normal play unchanged.
  * Implemented in all 43 engine builds via shared `common/fb_macros_impl.h`
    (7 mains + extras): on a physical trigger edge, that player's input fields
    are injected over the next frames at the exact point `inputrefresh()` feeds
    the engine's combo history (`combokey`/`inputtime` in legacy builds,
    `command_input_history` in 8025/8025_webm), so `check_combo` recognises the
    move naturally. `F`/`B` resolve against the character's facing on every
    step (left/right), normal input is ignored while playing, repeated keys get
    a release frame, sequences are capped/compressed to the ~50-tick combo
    window, and macros are disabled in menus/cutscenes/replay (`A_REC_PLAY`).
    Per-character macros check the player's current model; game scripts cannot
    trigger macros.
  * `--macro-test` writes `ROMBOR_MACRO_JSON` lines (config, warnings,
    triggers, per-frame inject with facing/resolved direction, special
    animation id/name recognised, complete/skip) to `OpenBorLog.txt` and
    stderr. `docs/macros.md` documents the format and Romset Studio writer
    notes; linked from README/options docs. Verified specials on 8025
    (Avengers Template 2, global), 4153 (Street Fighter Legends, per-character
    ryu fires / guile skipped), 7735 (Special Squadron Cyberman) and 3711
    (Balance of Power) with both facings; 15-game gameplay regression without a
    macro file passes; all 7 main + 43 full engines, standalones, both libretro
    DLLs and updater built with zero warnings.
* **Stuck-games fixes (auto-start, 4153 cancel alias, fixed copies)**:
  * `--auto-start` / gameplay-test now chooses the first playable level set in
    the Game Mode menu instead of a scene-only set, so **Kill Ryu 2** and
    **Mortal Kombat Konquest** reach `Gameplay OK` on all 7 main engines
    (previously they looped through the How-to-Play / Prologue sets and stayed
    at select). Auto-start also drives level-based custom menus (movement and
    confirm keys, e.g. Downtown Nekketsu's endlevel branch menus), and shortens
    the select-ready delay under `--auto-start` only. Normal play is unchanged.
  * State detection now treats a level in a set named `MENU`/`TITLE` as a menu
    screen only when its own level file or branch is menu/title/select, so real
    stage branches in Downtown Nekketsu are reported as gameplay.
  * Engine 4153 accepts the `A1` cancel alias (already accepted by 3711 and
    newer engines), matching `A`; Downtown Nekketsu reaches `Gameplay OK` on
    4153/6391/7555/7735/8025/8025_webm (build 3711 is too old for this mod's
    scripts).
  * Fixed copy of **Demon Sluga 2021-10-09** (stray `#openborconstant()` fixed
    in 10 model files / 24 places, plus 5 UTF-8 entry names renamed to the
    Latin-1 bytes the content references) passes `Gameplay OK` on all 7 main
    engines. Fixed copy of **Downtown Nekketsu Monogatari Demo v220716**
    moves `keyall.c` declarations to the function top for 3711's parser.
    **Power Rangers It's Morphin' Time v1.0 / demo 1**: the 2025-12-24 demo
    `Logs\popherogames.pop` is an Enigma Virtual Box `EVB` external filesystem
    whose `Data` tree is byte-identical to the v1.0 PACK (the demo exe's own
    Enigma VFS only holds a 0-byte `Paks/MMPR_DEMO.pak` placeholder); no
    hidden `triarrow` files exist. The original game exe is a modified
    OpenBOR v3.0 (compile date May 12 2023) that ignores undefined model-file
    `load` dependencies and supports `atan` / `openborvariant("cheats")`.
    All engines now warn and skip an undefined `load` model dependency
    instead of aborting; engines 7530/7555/7735/8025 restore the legacy
    `openborvariant("cheats")` variable; engines 6325-8025 return 0 for
    `xpos`/`ypos` while no level is loaded instead of throwing a script
    exception (fixes the menu exception during `--unlock-secrets`). A fixed
    PACK commenting out the 43 undefined `load` lines in 20 model files is
    at `Fixed\Power Rangers It's Morphin' Time\Paks\` (SHA-256
    `fc6530b7...`). Both the original PACK and the fixed PACK reach
    `Gameplay OK` on 6330/6391/7555/7735/8025/8025_webm (chosen 8025);
    cheats: lives/health/one-hit PASS, credits FAIL (matches baseline),
    unlock/start-as N/A (no secret characters). After the running Romset Studio
    instance closed, the compatibility cache was backed up and updated
    (11 re-added stale extracted-pipeline records removed; 32 user marks
    preserved), the original v1.0, demo and fixed copy records set to Working
    8025 with the cheat results, and both bundled test DBs plus
    `docs/TESTED-GAMES.md` regenerated (2 pre-existing library file paths
    were no longer present on disk).
  * Compatibility cache cleaned: 22 stale extracted-pipeline records removed
    (11 extracted-pipeline results moved to their library pak keys, no user
    marks touched, 32 marks preserved); fixed-copy and newly-passing game
    results added. Bundled test DB regenerated in both data folders and
    `docs/TESTED-GAMES.md` regenerated. Rebuilt all engines, standalone
    executables and libretro DLLs with zero warnings; 15-game auto-start
    regression across the 7 main engines passes 15/15; installed to the
    Romset Studio emulator folder with backup.
* **Tested games**: both bundled test-results databases and
  `docs/TESTED-GAMES.md` regenerated for the release: **523 games**,
  **521 gameplay passes**, 294 passing all recorded tests.
* **Version / updater**: release label updated to **1.0 beta 3** in binaries,
  libretro info files and docs; tag `v1.0-beta3` (semver `1.0.0-beta.3`). The
  self-updater parses `1.0 beta 3`, `v1.0-beta3` and `1.0.0-beta.3`
  equivalently, sees beta 3 as equal to its own tag and newer than 1.0 beta 2.
* **Build / release**: rebuilt all 7 main + 36 extra engines (43 builds), both
  standalone executables, both libretro DLLs and `romsetbor-updater.exe` with
  zero warnings; packaged the Windows x64 release zip, installed to the Romset
  Studio emulator folder with backup, and verified smoke play plus save/load.

## RomsetBOR 1.0 beta 2 (2026-12-19)

* **Dungeon Magic heap corruption (0xC0000374)**: root cause was the model
  parser writing `newchar->defense[tempInt + STA_ATKS - 1]` and
  `newchar->offense_factors[tempInt + STA_ATKS - 1]` past the allocated arrays
  for out-of-range `defense/offense normalN` entries (Dungeon Magic uses
  `normal12/14/19` without `maxattacktypes`). Added bounds checks with a logged
  warning in all 43 engine sources (main 7 + extras); out-of-range entries are
  ignored. Retested Dungeon Magic on 4153 with baseline/lives/credits/health/
  one-hit/combined cheats: all exit cleanly with `Gameplay OK`.
* **Content tolerance (warn + continue, no behaviour change when content is
  valid)**: duplicate model names keep the first definition and warn/return it
  (Godzilla `Digging2`, Nekketsu `B-RikiEF-A`); missing `alternatepal` files are
  skipped with a warning; missing sprite frame images are skipped as invisible
  frames with a warning (MK `rflames.txt` `breath01.png`); a `cancel` command
  missing its integer hit count defaults to `0` (no hit requirement) and warns
  without consuming the next input token (Godzilla Mothra `cancel 3 5 a
  freespecial6`). Applied across all engines; pre-checks for unlock/start-as
  ignore missing alternate palettes.
* **Retested new games**: Godzilla Ultraman Gamera 3.0 reaches `Gameplay OK` on
  7555/7735/8025; Nekketsu Kouha Kunio-Kun Re v0.03 reaches `Gameplay OK` on
  7735/7555/6391/8025; Mortal Kombat - The Chosen One v0.6.3 reaches gameplay
  on 8025. Final Blow Beta v1.0 remains unsupported (duplicate script parameter
  and missing arguments in `scripts.openbor`; game script bug, no safe generic
  tolerance).
* **Dungeon Magic and cheat retests**: Dungeon Magic on 4153 passes baseline
  and lives/credits/health/one-hit/combined runs with exit code 0 and
  `Gameplay OK`; Godzilla (7735), Mortal Kombat (8025), Nekketsu (7735) and
  KunioLA (8025) pass their cheat retests. A 32-game multi-engine gameplay
  regression sample (including LNS V04.3/Napalm Hack, KoV, Golden Axe Myth,
  AvP, TMNT and SORX) passes 32/32.
* **`--start-as random`**: picks a truly random selectable player model using a
  per-run seed (`ROMBOR_START_AS_SEED=<n>` override), excludes the placeholder
  model named `random`, logs the seed and choice, and keeps the same pick on
  repeated select calls. Retested KunioLA v1.52 across seeds 1-5 (different
  selectable players chosen) plus Avengers United Battle Force, Sega Brawlers
  Megamix and Barbarian + Axe of Rage; updated `cheat_sweep` evaluation for
  random picks.
* **Custom-engine and broken-download titles**: the 5 no-`.pak` folders
  (Downtown Nekketsu Monogatari Demo, FINAL DOUBLE DRAGON v2.2, New Double
  Dragon IV, Ninja Warriors Again RX, Power Rangers It's Morphin' Time) use
  Enigma Virtual Box (`EVB`) containers/embedded executables, not loose OpenBOR
  data folders or PACK/SPAK paks; documented as **not supported (custom
  engine)**. The 6 zero-byte placeholder paks from the incoming batch are
  documented as **broken downloads**.
* **Version / updater**: release label updated to **1.0 beta 2** in binaries,
  libretro info files and docs; tag `v1.0-beta2` (semver `1.0.0-beta.2`). The
  self-updater version parser now splits alphanumeric tokens (`beta2` ==
  `beta 2` == `beta.2`), so 1.0 beta 2 is seen as newer than 1.0 beta and equal
  to its own release tag.
* **Build / regression / release**: rebuilt all 43 engines, both standalone
  executables, both libretro DLLs and `romsetbor-updater.exe` with zero
  warnings; 32-game multi-engine gameplay regression sample (including LNS,
  KoV, Golden Axe Myth, AvP, TMNT and SORX) passes 32/32; changed-game gameplay
  and cheat retests pass; compatibility cache backed up/updated preserving all
  32 user marks; bundled test DB regenerated (502 records, version 2026-12-19)
  in both data folders; `docs/TESTED-GAMES.md` regenerated (502 games, 499
  gameplay passes, 292 pass all tests). Self-update integration tests pass and
  `v1.0-beta2` is treated as equal to installed `1.0 beta 2` (and newer than
  `1.0 beta`).

## Public release docs and Linux/macOS CI (2026-12-18)

* **README and release documents**: README rewritten for the first public
  release at <https://github.com/emperorgr/RomsetBOR>, covering all fixes and
  features since FartsBOR, Windows install/run, and marked **BETA** Linux x64
  and macOS (arm64/x64) install/run sections (macOS is untested and unsigned;
  right-click Open or `xattr -dr com.apple.quarantine`). Added
  `RELEASE-NOTES-1.0-beta.md` and `.github/ISSUE_TEMPLATE/bug_report.md`.
* **Tested-games document**: added `tools/gen_tested_games.py`, which reads the
  sanitized `RomsetStudio.testresults.json` (and an optional read-only cheat
  sweep for start-as rows) and generates `docs/TESTED-GAMES.md` with summary
  counts, a "Passes all tests" section and other results with notes (no paths).
* **Linux/macOS CI**: `.github/workflows/release.yml` now triggers on release
  published and `workflow_dispatch`, builds the 7-engine Linux x64 standalone
  and macOS arm64/x64 standalone packages, downloads the existing release
  `SHA256SUMS.txt`, appends the new asset hashes and re-uploads with
  `gh release upload --clobber`.
* **Windows-only self-update on non-Windows builds**: the Makefile skips the
  updater helper on non-Windows and the standalone host compiles out the
  update menu/startup check on Linux/macOS; the Windows build is unchanged.
  Linux standalone links SDL2 plus OpenGL (`-lGL`); macOS links the OpenGL
  framework.
* **Internal docs moved out of the public tree**: old batch notes, engine-test
  notes, save-state feasibility note, release checklist and log reports moved
  to the gitignored local `local_docs/` folder (not deleted).
* **Windows release zip** rebuilt with the updated docs and regenerated
  `SHA256SUMS.txt`.

## Knights Of Valour biased pak offsets (2026-12-17)

* **Engine 4153 profile**: the Knights Of Valour pak directory stores every
  `filestart` with a constant `0x220d9` bias; the game's bundled exe subtracts
  it in its cached reader. The new `OB_PROFILE_KOV` profile subtracts the bias
  for Knights Of Valour paks.
* **Build detector and character list**: `common/detect.c` also detects biased
  offsets that are still inside the file size by checking the first file's
  image/audio signature at byte 8 and at the stored offset, so `--list-characters`
  and `--detect-build` read KoV paks correctly.

## Self-update (2026-12-18)

* **RomsetBOR self-update**: the F1 options menu (still pauses the game and
  shows the move list) now has **Check for updates**, **Check at startup**
  (OFF by default, saved as `check_updates_at_startup` in `romsetbor.ini`
  without changing any other config line) and **Rollback last update**.
  Checking shows the installed/latest version, the chosen asset and the
  release notes, then asks Yes/No before downloading anything.
* **GitHub release check/download** uses WinHTTP directly (no curl/extra
  dependency): `https://api.github.com/repos/emperorgr/RomsetBOR/releases/latest`,
  base URL overridable with `ROMSETBOR_UPDATE_API_BASE` (or
  `RS_UPDATE_API_BASE`). The release format matches Romset Studio:
  `romsetbor-windows-x86_64.zip` (or another Windows x64 RomsetBOR zip) plus
  `SHA256SUMS.txt` (or `<asset>.sha256`). A missing hash or a SHA-256 mismatch
  refuses the update before any engine file is touched or backed up. Zip paths
  are validated; Saves/captures/OpenBOR/paks/config entries are refused.
* **Safe swap and backups**: the verified zip is staged under `updates_tmp\`
  and `romsetbor-updater.exe` (launched hidden) waits for the engine PID to
  exit, copies the current engine files (including `romsetbor*.exe/.dll/.info`
  and every overwritten file) to `backups\updates\<timestamp>\`, swaps the
  staged files in and optionally relaunches. Rollback restores the newest
  backup through the same helper and removes files that the update created.
  Games, paks, `Saves\`, `captures\`, `OpenBOR\` user data and config are
  never modified.
* **Hidden from Romset Studio**: `ROMSET_STUDIO_LAUNCH=1` or `--studio-launch`
  hides/disables the update menu items, startup checks and update run modes.
  Romset Studio now sets `ROMSET_STUDIO_LAUNCH=1` when spawning engines.
* **Diagnostics/tests**: `--check-updates` (JSON check, no download),
  `--install-update` (verify/stage + helper), `--rollback-update`,
  `--update-menu-dump` and `--save-check-at-startup on|off`; local fake HTTP
  server tests in `test/test_self_update.py` cover config preservation, the
  happy path/swap/backup/rollback, hash mismatch, missing hash, helper PID
  wait and Studio-launch hiding. Version label stays **1.0 beta**.

## Phase 6330 cheats + start-as/unlock fixes (2026-12-17)

* **Engine 6330 direct cheat hooks**: ported the common cheat implementation
  (`lives`, `credits` high-water, `health`/invincibility, `onehit`,
  `unlock-secrets`, `--start-as`, `ROMBOR_CHEAT_JSON` status) into the extra
  engine 6330 used by Final Fight LNS V04.3 and Napalm Hack v1.1b, respecting
  its FFLNS deferred model loading (the roster is only marked selectable and
  models load on demand; model header `type`/`secret` are peeked once when
  caching). Added feature bits so Play/sweep enable the hooks. The other
  extra engines are not selected by any library game and do not even expose
  the settings/feature hooks, so they were left unchanged.
* **Start-as reporting/validation**: `cheat_state` now reports the entity's
  default player model instead of a temporary weapon model (`Cursor`/`endbox`
  no longer hide the real character), JSON-escapes quoted model names
  (`Solid_Snake"`), matches quoted names robustly and refuses non-player
  utility models or models without an idle animation. Hidden-character
  detection in `--list-characters` now emits the model type and the library's
  character scanner ignores `type none` utility models.
* **Crash fixes**: NULL auto-chain animation dereferences in `player_think`
  are guarded across all main engines (fixes the 0xC0000005 when starting as
  incomplete hidden `Mighty` models); `adjust_base` guards a NULL animation
  (Crisis Evil 2 3D hidden `LSK_Fest`, now refused as unplayable by
  `--start-as`); `unlock-secrets` pre-checks referenced sprite/palette assets
  and skips hidden models with missing files (Shiva And Lisa I missing
  `data/chars/misc/burn/boss/burn1.gif`) instead of exiting.
* **Sweep**: full-library cheat sweep merged into the compatibility cache
  with 0 FAIL / 0 CRASH rows; affected games and 20 passing regression games
  (including SOR Z 3 3711, Batman 4153, Nintendo Vs Sega 7735, SORX v36
  8025_webm, Scorer 7735, and both LNS 6330 games) re-tested with installed
  engines, Play-like flags, hidden desktop and keep-awake.

## Cheat fixes (2026-12-17)

* **Credits cheat keeps the maximum**: `--cheat-credits` now tracks a per-player
  and shared-credit high-water mark (like the lives cheat) instead of writing
  `CONTINUES` every frame. Games whose baseline credit count is higher than
  `CONTINUES` (for example Saint Seiya Death And Rebirth on 7555 and Vermilion
  Sword on 4153) no longer drop to a lower credit count when the cheat is on.
  Rebuilt `romsetbor.exe` and `romsetbor_full.exe` with 0 warnings; installed
  into `the emulator folder` (backup
  `romsetbor_backup_2026-12-17`).

## Release hygiene, zero-warning builds and docs (2026-12-16)

* **Zero-warning release builds**: all four Windows x64 release builds
  (`romsetbor.exe`, `romsetbor_full.exe`, `romsetbor_libretro.dll`,
  `romsetbor_full_libretro.dll`) rebuild from a clean `obj/` with no compiler,
  preprocessor or linker warnings. Build logs are kept outside the repo under
  `target/rs_logs/romsetbor-release-build-*.log`.
  * `Makefile.common`: fixed the awk `\#` regexp escape warning.
  * `common/libretro.c`: bounded `compute_paths()` and widened `engine_root`
    so the `"%s%d/"` engine directory cannot truncate.
  * `Makefile`: kept `-Wall` for host code and silenced the legacy upstream
    engine/dependency warning categories (`-Wstringop-truncation`,
    `-Wstringop-overflow`, `-Wformat-truncation`, `-Wformat-overflow`,
    `-Wmisleading-indentation`, `-Wpointer-to-int-cast`, `-Waddress`,
    `-Wmultistatement-macros`, `-Wmemset-elt-size`, `-Wmaybe-uninitialized`,
    `-Wtautological-compare`, `-Wenum-int-mismatch`, `-Wunused-value`).
  * Engine 7530: bounded NUL-terminated copies in `glue_set_paths()`,
    `savelevelinfo()` and `selectplayer()`; removed the always-true platform
    array check; matched `find_ent_here`/`set_blockpain` prototypes to their
    enum parameters; fixed the `stringify` token append; guarded the
    `_WIN32_WINNT` define in `ram.c`; printed `VT_PTR` values as 64-bit
    unsigned; bounded the `fademusic` music-name copy.
  * Other engines/deps: guarded `_WIN32_WINNT` in 7142/7555/7735/8025;
    enlarged 3711 `jumpTargetType` to 2 bits so imported-script jump targets
    (`jumpTargetType = 2`) are no longer truncated to 0; fixed the
    `MAX_DOTS` off-by-one loop in 3711/4153; fixed host `main.c`,
    `gl_video.c` and `fb_trace.c` truncation warnings.
* **`--list-engines`**: now prints only the engine builds, one per line
  (exactly 7 in `romsetbor.exe`, 43 in `romsetbor_full.exe`; `auto` is no
  longer printed as if it were a build). `--engine auto` is unchanged.
* **Documentation accuracy**: README/options corrected for extra-engine
  auto-detection in the full build (still never a blind fallback), the
  `--quick-exit` requirement for Select+Start, 6330's skip-intro/auto-start
  support, width-based `--shader-auto`, current `romsetbor.exe` examples
  instead of stale `fartsbor.exe` names, and stb_image_write 1.19 in
  `CREDITS.md`. Per-file SPDX/licence headers added to the remaining guest
  CRT shader includes and bundled `.glslp` presets; `shaders/LICENSES.md`
  covers the full list.
* **Release package**: `out-release/stage` and
  `out-release/RomsetBOR-1.0-beta-win64.zip` rebuilt deterministically from
  the fresh binaries and current docs/shaders, with regenerated
  `SHA256SUMS.txt`. Engine start checks for all 7 main and 43 full builds and
  the final verification results were recorded in a local release checklist
  (kept outside the public tree).

## Fix 4 new games + legacy compatibility (2026-12-15)

* **Legacy 8025 assets and scripts**: restored static GIF/BMP/PCX loaders and Adam7
  interlaced PNG decoding (`source/gamelib/loadimg.c`); legacy hard-coded special sprites
  (`shadow1..6`, arrow) fall back from `.png` to `.gif/.bmp/.pcx`; `spriteq_add_sprite`
  ignores an invalid (-1) sprite id. Added the legacy `SAMPLE_*` constants in 8025/7735/7555
  and the old layout/runtime constants (`PLAYER_MIN_Z`, `PLAYER_MAX_Z`, `FRONTPANEL_Z`, ...)
  in 8025. Malformed legacy `delay delay 555` lines use the old `atoi` fallback and `cancel`
  may omit input steps. Top-level model `@script` no longer dereferences an uninitialised
  animation (`ani_id` starts invalid), and `load_palette` uses 32-bit palette entries
  (fixes the Marvel access violation).
* **Direct PAK lookup**: enabled the pack-table hash index for the 8025 direct reader
  (previously compiled only with `-DFAB`), and `isRawData()` now checks for a real loose
  `data/models.txt` instead of any `data` folder in the working directory. Large paks
  (Art of Fighting 888 MB, Marvel 587 MB, Sonic 515 MB) load in seconds instead of minutes.
* **Skip-intro cutscenes**: `--skip-intro` also skips level-order cut scenes in 3711, 4153,
  6391, 7555, 7735 and 8025, so Fighting Street's unskippable 39 s training GIF no longer
  consumes the gameplay-test window.
* **New games (8025/8025_webm, hidden/muted, 35 s target)**: Art of Fighting 3.0.4,
  Marvel Infinity War 100a, Sonic Revolution v12, Streets of Rage X v36 and Fighting Street
  1.0 all reach **Gameplay OK** (36.2 s / 38.0 s / 35.7 s / 36.0 s / 38.8 s). Art of
  Fighting 3.0.4 additionally passed combo cheats; Marvel 100a lives/credits/one-hit.
* **Regression**: SOR Z 3 (3711), Batman Metro City Mission (4153), Nintendo Vs Sega (7735),
  Scorer (4153 and 7735), Final Fight LNS V04.3 and Napalm (6330) remain gameplay-passing.

## Scorer 4153 + capture/input fixes (2026-12-15)

* **Scorer on 4153/3711**: `execute_animation_script()` now checks that the script has a
  `main` entry (`pinterpreter->pMainEntry`) before `Script_Execute`. Helper-only
  animationscript files such as Scorer's `data/chars/misc/portFX.txt` (no `main`) no longer
  raise `exception while executing script 'animationscript'` on New Game. Verified
  `Gameplay OK` on 4153 (34.8 s, log score 20) and 7735 (34.9 s, log score 0).
* **Gameplay/input start after engine load**: `retro_load_game()` releases the input and
  gameplay bots as soon as `startup_done()` is true. Older engines write their
  `Loading models ... Done!` lines directly to OpenBorLog, so the log-callback signal never
  arrived and tests/captures waited for the two-minute frame fallback.
* **Capture + video snap together**: when `--auto-clip` finishes with `--capture-exit`,
  `finish_auto_capture()` saves the already-collected screenshots (`title.png`,
  `gameplay.png`, ... and `capture.json`) before quitting; the old direct `quit` dropped
  them when the clip finished first. Final Fight LNS V04.3: `title.png`, `gameplay.png`
  and `preview.mp4` captured through the app media path on the hidden desktop, muted.

## LNS crash + large-PAK index (2026-12-14)

* **Final Fight LNS / Napalm after mode select**: deferred `load` entries were missing from
  `findmodel()` when the select/skipselect/subclass/entity-model code asked for them,
  causing a NULL dereference in `load_playable_list` (gdb). `findmodel_cached()` and the
  select navigation now load the needed cache entry on demand; the LNS character roster is
  no longer parsed up front. Napalm and V04.3 reach real gameplay (55.6 s / 55.4 s in the
  bot, 14 / 21 entities).
* **PAK directory index for packs above 2 GiB**: the 6330 direct 64-bit reader now caches
  the PAK header once and looks names up in the filename list instead of re-reading the
  whole 60k-entry header for every file. Startup and the select screen on V04.3 are fast.
* **6330 lifecycle log to the host**: 6330 forwards `Loading models` / `Level Loaded` to the
  standalone so its gameplay clock and input start at the right point.
* **Gameplay test** no-frame watchdog raised from 10 s to 60 s; a long model/select load is
  not a hang.

## Engine choice + compatibility phase (2026-12-14)

* **64-bit PAK32 reader in 6330** (V04.3, 2.7 GB): `paksize`, `pak_headerstart`,
  `pak_headersize` and the header sector math are `long long`; files above 2 GiB use
  the direct 64-bit reader. `common/detect.c` uses `_fseeki64/_ftelli64` on Windows.
* **FFLNS deferred `load`**: under the `Final Fight LNS` profile, `load` models are
  cached like `know` and parsed on demand in `spawn`; `cache_model` skips the startup
  name peek for deferred entries. Napalm starts in 0.7 s and V04.3 in 14.8 s (own LNS
  exe ~4 s). Profiles now reach the engine on a normal Play launch too.
* **Long save paths (savefilestream)**: `dirExists` used a 128-byte buffer in all 42
  engines; widened to 1024 bytes (`getPakName` too). Scorer's app-style long save path
  now loads and plays on 7735/6391.
* **Binary/NUL text files**: `getNewLineStart` advances one byte on NUL instead of
  returning 0 (all 42 engines), and `init_videomodes` stops on a zero advance; Knights
  Of Valour no longer hangs on its binary `video.txt`/encrypted data.
* **Gameplay bot**: `--auto-start` presses Start through the title screen, the main
  menu and the mode/select screens instead of jumping past the title; the app's
  gameplay test passes it. Ikari Warriors 2010 on 4153 reaches 30 s of gameplay.

## 1.0 beta release preparation (2026-12-14)

* Version labels: the standalone banner, `--help`, `--version`, the startup
  trace and `retro_get_system_info()` report **RomsetBOR 1.0 beta**; each
  engine's own build number is unchanged. Romset Studio remains 1.0.0.
* New release documents: this expanded README, `CREDITS.md`, `QUICKSTART.txt`,
  a local release checklist and the local `RomsetBOR-1.0-beta-win64.zip` release
  package with `SHA256SUMS.txt`.
* `LICENSE` keeps OpenBOR's full BSD 3-clause text and original notices and
  adds the RomsetBOR notice.

## Crash fixes

* **7735 PNG / Shell Shocked crash (2026-12-14).** Older engine sources typed
  `UInt64` as `unsigned long` under `__x86_64__`. Every previous Windows
  release was 32-bit, where `long` is 32 bits; the 64-bit LLP64 build truncated
  `SwapMSB64()`, so every PNG signature compare failed and `loadsprite()`
  returned NULL. Shell Shocked's PNG select/mode previews then raised a script
  exception (`drawsprite(NULL, ...)`) and a follow-up `free()` exception at
  shutdown. Backported the upstream 8025 `SInt64`/`UInt64` typedefs
  (`s64`/`u64`) to engines 3711, 4153, 4432, 4453, 4456, 4574, 4580, 4583,
  4596, 4624, 4626, 4642, 4665, 4682, 4696, 4742, 4750, 4905, 5134, 6119,
  6175, 6187, 6196, 6212, 6223, 6238, 6258, 6271, 6276, 6291, 6297, 6315,
  6325, 6330, 6384, 6385, 6391, 7142, 7530, 7555 and 7735. PNG assets now load
  in every engine.
* **3711 player-slot crash (2026-12-12).** 3711 now clears old `player[]`
  entries on character select, matching the other engines. This removes the
  A Tale Of Vengeance crash when the lives cheat was applied during selection.
* **Import/compile crash in 3711 (2026-12-14).** 3711 received the working
  `#import` implementation from 4153: imported scripts are indexed by function
  name, calls resolve into the imported file, and the jump-target conversion no
  longer overwrites the function pointer. Streets Of Rage Z 3 (Build 3780),
  whose `animationscript` imports `pblock.c`, now compiles and plays.
* **Model-cache abort during automation (2026-12-14).** The gameplay and
  capture bots wait for the engine's model-cache log line before pressing
  buttons. Pressing Start during a long load could abort the cache in large
  mods (Final Fight Gold Plus LNS stopped at Zangief with "Invalid animation
  name"). The gameplay test's no-gameplay timeout now starts after loading, and
  a 20-second no-frame safety net still applies once the game has started.
* **Startup pacing (2026-12-14).** The standalone host no longer paces startup
  at 60 fps. It used to sleep between startup yields, so every model load waited
  for the frame clock; large mods now load at full speed.

## Compatibility

* **Per-game compatibility profiles (2026-12-14).** Profiles are keyed by the
  game path in `common/fb_profile.h` and passed to the engine through
  `ob_engine_settings.compat_profile`:
  * `Ghosts 'N Demons` — empty-value leniency for an uninitialised global used
    as a numeric level-property value.
  * `Final Fight LNS` — a 60-minute startup limit for the very large model
    cache (about 37 minutes on the test machine).
* **LNS fields in engine 6330 (2026-12-14).** Diffing the game's own
  executable added entity properties `nextforcedirection` (one-shot direction
  override for the next landed attack) and `overridenextforcedirection`, the
  model command/entity property `ignore_projectile_wall_collision` (projectiles
  pass through walls and obstacles), `flashoverride` with `overridesource` /
  `overridetarget` sub-properties, and the `in_sa_count` openborvariant
  (returns 0; the mod does not read it).
* **2009-era layer functions (2026-12-14).** Engines 4153 and 6391 accept
  `changebglayerproperty()` and `changefglayerproperty()` with
  `index, "enabled", value`, and `changelevelproperty("rock", ...)` as an alias
  of `rocking`. 4153 also accepts an uninitialised global as a numeric
  level-property value for the Ghosts 'N Demons profile.
* **`know` model aliases (2026-12-14).** A `know` model entry keeps its
  `models.txt` name as an alias after the model file renames the cache entry
  (for example `know ycoin` whose model is called `Yoshi Coin`). Level
  `item`/spawn references by the original name resolve again on 3711, 4153,
  6391, 7555, 7735 and 8025.
* **Duplicate `background` lines (2026-12-14).** A second `background` line in
  a level is warned about and ignored instead of stopping the level
  ("Background is already defined!") on 3711, 4153, 6391, 7555, 7735, 8025 and
  6330.
* **SPAK reader (2026-12-12).** Read-only `SPAK` support was added to the
  packfile layer of engines 3711 and 4153: `SPAK` detection in `pak_init`, a
  direct table reader, per-handle data shift and cached mode disabled for SPAK.
  Night Slashers X 2021 and Infection 2720 now load and reach gameplay on 3711.
* **Pak offset shim (2026-12-12).** Valley-era PAK files that add a 32-bit base
  to every `filestart` (Warriors of Fate 2013) are read through a validated
  offset shim used by both detection and the engine readers. The first file must
  still begin at byte 8 and every corrected entry must stay inside the data
  area.
* **64-bit large paks (2026-12-12).** Windows engine readers use 64-bit `lseek`,
  so PAK32 archives above 2 GiB can be addressed where the rest of the build
  supports it. Final Fight LNS Ultimate's 2.7 GB table (68,564 entries) is read;
  remaining failures are engine/script and GIF-loader issues, not table
  offsets.
* **Sprite offset gfx properties (2026-12-13).** Sprite-offset graphics
  properties used by newer mods are accepted by the relevant engines.
* **Forced-engine retests (2026-12-12).** Fourteen games that failed under Auto
  were re-tested and work with a forced engine: Aliens Survival, Castlevania
  Dracula LCD, Final Fight Special Edition, Scorer and Super Final Fight Gold
  Plus Lns on 4153; Night Slashers X Advanced on 6391; Ed Edd N Eddy, Evil
  Dead 2, Final Fight Hyper 2, Final Fight Luta, Samurai Pizza Cats Demo 2,
  Streets Of Fighting Final Edition, Streets Of Rage Silent Hill and TMNT Shell
  Shocked on 7735.
* **Per-game exception phase (2026-12-14).** Streets Of Rage Z 3, Ghosts 'N
  Demons, Strider 2, Nintendo Vs Sega, TMNT Shell Shocked and Final Fight LNS
  Ultimate Napalm Hack were re-tested. Five reached gameplay; FFLNS Napalm
  loads to the main menu with no script errors after the 37-minute model cache,
  but the automated bot does not reach gameplay.

## Features

* **Controllers and controls INI (2026-12-12, Batch E1).**
  `gamecontrollerdb.txt`, raw joystick fallback, hot-plug,
  `romsetbor_controls.ini`, per-player GUID lock, deadzone, analog D-pad,
  fast-forward binding, macros, `--list-pads`, `--pad-test`, F1 move list and
  F2 input strip.
* **Exit-game combo (2026-12-12, refined 2026-12-13).** The host gained
  `OB_ACTION_EXIT`, `exit`/`exit_game`/`quit` action names, `+` combinations,
  `all_bindings` and `ob_input_exit_game()`. The default is
  `gc:select+gc:start` held for 2 seconds; older controls files keep that
  default, and keyboard Esc remains independent.
* **Gameplay helpers (2026-12-12, Batch E2).** Cheat-menu override, skip intro,
  auto-Start, fast-forward, quick exit, skip outro and skip endings.
* **Direct cheats, unlocks and character tools (2026-12-12, Batch 2).** For the
  seven main builds: `--cheat-lives`, `--cheat-credits`, `--cheat-health`,
  `--cheat-onehit` and matching INI keys. `--unlock-secrets` exposes hidden
  `type player` and `know` models; `--start-as <character>` skips selection;
  `--list-characters` prints the roster as JSON; `--cheat-status` appends JSON
  state for tests and Romset Studio. Extra builds log that the options are not
  available.
* **Gameplay test (2026-12-12, Batch 1w).** `--gameplay-test <json>` with
  `--gameplay-seconds` and `--gameplay-exit`: skip intro, auto-start, auto-play
  the first character on stage 1, and pass only after 30 seconds of real level
  play with entities and advancing frames. Detects black/frozen screens, return
  to menu, early game over, engine exit and frame hangs; writes one JSON result
  and a `ROMBOR_GAMEPLAY_JSON` log line.
* **Play-like gameplay driver (2026-12-13).** The bot walks, attacks and jumps
  in a more game-like pattern instead of only pressing fixed buttons, and the
  title/menu detector treats a custom title or menu level as a title rather than
  gameplay.
* **Skip-intro title/menu fix (2026-12-13, Batch 2c).** Skip-intro and the
  gameplay verdicts now handle mods whose title screen is a normal level set,
  and title captures are recorded correctly.
* **Auto-capture and video snap (2026-12-12, Batch E4; mute/audio 2026-12-13,
  Batch 1y).** `--auto-capture title,select,gameplay,gameover,stage` drives the
  game and saves scored PNGs plus `capture.json`. F12 screenshots,
  `--extract-assets`, F9 recording, `--auto-clip` and `--auto-clip-gameplay`
  cover media capture. `--capture-mute on|off` mutes the SDL speaker queue
  during capture while still feeding audio to the recorder; `--capture-audio
  on|off` chooses whether the clip contains game audio. Video snap defaults to
  30 seconds in Romset Studio and is saved as `preview.mp4`.
* **OpenGL and shaders (2026-12-12, Batch E3).** libretro `.glslp` presets,
  auto preset by resolution, integer/fit/stretch scaling, aspect modes,
  shader hotkeys F3/F4 and offline `--render-preview`.
* **Translation (2026-12-12, Batch E2).** `--translation` UTF-8 tables,
  `[scene]`/`[script]` sections, ASCII transliteration, and `--dump-text` to
  collect the strings actually displayed.
* **Designed-build detection (2026-12-12, Batch E5).** `--detect-build`,
  `--detect-build-batch`, command/script vocabularies generated from engine
  sources, hints from logs/exe names/file-name tags, confidence scores and the
  new "newest on a tie" Auto rule; `--auto-legacy` keeps the old rule.
* **Self-contained libretro cores (2026-12-12).** Windows cores are built
  without `libwinpthread-1.dll` and export `retro_init`, `retro_run`,
  `retro_load_game` and `retro_get_system_info`. `tools/build-dll-main.sh` and
  `tools/build-dll-full.sh` produce the main and full cores.
* **Headless smoke-test frontend (2026-12-12).** A Windows build of
  `test/frontend` runs a fixed number of frames and can dump frames/audio
  without a window.

## Tooling and distribution

* **Renamed to RomsetBOR (2026-12-12).** Executables are `romsetbor.exe`,
  `romsetbor_full.exe`, `romsetbor_libretro.dll` and
  `romsetbor_full_libretro.dll`; host config files are `romsetbor.ini` and
  `romsetbor_controls.ini`; the trace environment variable is
  `ROMSETBOR_TRACE` (`FB_TRACE` is still read as a fallback).
* **Build scripts (2026-12-12).** `tools/build-release-main.sh`,
  `tools/build-release-full.sh`, `tools/build-dll-main.sh`,
  `tools/build-dll-full.sh`, `test/build_frontend_win.sh` and
  `tools/sdl2-config-static`; release builds link SDL2 statically and write UCRT64
  logs under `logs/`.
* **Engine import and table generation (2026-12-12).**
  `tools/import_engine.py`, `gen_engine_table.py`, `gen_detect_tables.py`,
  `pak_fix_magic.py`, `pak_replace.py` and `sorx_renamable.py` document and
  automate the upstream build import and detection vocabularies.
* **Library and testing documentation (2026-12-12/13).**
  `docs/ROMSETBOR_OPTIONS.md` records the option surface; the batch, test
  matrix and cleanup notes are kept in the local internal docs folder.
* **Release package (2026-12-14).** `out-release/RomsetBOR-1.0-beta-win64.zip`
  contains both executables, both libretro cores and `.info` files, README,
  LICENSE, CREDITS, CHANGES, QUICKSTART, `gamecontrollerdb.txt`, the shader
  presets and `SHA256SUMS.txt`.
* **Cleanup (2026-12-12, Batch 2).** Old FartsBOR build/test output, maps and
  logs were removed; release scripts moved to `tools/`.

## Inherited from FartsBOR (2026-12-07 baseline)

FartsBOR already provided the multi-engine OpenBOR loader, the controller
database and controls INI, cheat-menu override, skip intro/auto-Start, skip
outro/endings, OpenGL renderer with GLSL presets, screenshots/auto-capture,
video recording, asset extraction, translation hooks, F1/F2 overlays and
`--detect-build`. RomsetBOR keeps those features; the sections above describe
what changed after the fork. FartsBOR is by zanac:
<https://github.com/zanac/FartsBOR>. OpenBOR is by the OpenBOR Team / Senile
Team, maintained upstream by DCurrent and contributors:
<https://github.com/DCurrent/openbor>.
