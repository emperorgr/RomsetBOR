# Changes

## RomsetBOR 1.0 beta 9 published (2026-12-30)

The entries below down to "RomsetBOR 1.0 beta 9 (2026-12-26)" are part of the
published beta 9.

### Fixes from the code audit

* Saves: safer backups and save-info writes, ".." rejected in save paths, and
  saves written to the normal `Saves` folder while the game folder was not
  writable are copied back later (existing files are backed up first).
* Self-update: no redirect from https to http, new files are rolled back on
  failure, stricter file-name checks.
* Fixes in save-state loading, key bindings, macro escapes, shader loading,
  menu restart, weapon retry, detection, game database, cheats and build rules.
* Windows programs use UTF-8 paths (Windows 10 1903 and newer); the Windows
  libretro cores redirect file functions to the Unicode ones.
* Removing an older document file of a loose-file game is now noticed.

## Infinite special gauge and Give weapon (unreleased)

* **Infinite special gauge** in the F1 Cheats tab for all 9 main engines,
  plus `--cheat-special` / `cheat_special=on` and the `special` runtime-cheat
  token. It keeps player MP at the model maximum every update, covering
  AvP's special gauge (entity MP spent by `energycost`/`mponly` and script
  `changeentityproperty(...,"mp",...)`), other engine MP/energy costs, and
  the native Infinite Energy bit on 7555/7735/8025.
* **Give weapon** in the F1 Cheats tab: Left/Right cycles None plus the
  current character's usable weapon item models. The list is built from the
  game's real pickup models (`type item`, `subtype weapon`, `weapnum N`), shows
  the cleaned item display name (e.g. `Knife`; underscores become spaces, words
  capitalised; weapon/slot numbers are not appended normally, only as a minimal
  distinguisher for duplicate names or unnamed models), and only includes items whose weapon-list
  slot exists for the current character (loaded or lazily loadable models;
  items that the engine would consume as health/score/ammo pickups are
  skipped; the target model must differ from the character's base form and
  must not consist only of empty attack-animation stubs, excluding
  same-looking forms and empty/vehicle alternate forms that would silently
  no-op or crash).
  Enter gives the chosen item to player 1 through the engine pickup
  path: the item is spawned at the player, its pickup script runs, and the
  engine's `didfind_item()` drops the old weapon, sets `weapent`, switches the
  model through `set_weapon`, and applies ammo/limited-use state (`shootnum`
  on older engines, `use_count` on 7555+). Choosing None drops the held weapon
  and restores the default model. Weapon-list model switching is kept only as
  a fallback when a game defines no weapon item models at all; when the game
  has weapon items but the character cannot use any of them, the row shows
  "No usable weapons" and Enter reports the same. Character or level changes
  clear the gift, death waits for the respawned player and reapplies the same
  character's choice, and all paths avoid dead/missing entities without
  crashing.
* **3711 model-switch crash fix for Night Slashers X 2021-09-15.** The 3711
  `ent_set_model()` sync-animation path now checks that the target model has a
  usable animation for the current `animnum` and clamps `animpos` to the new
  animation's frame count (the guard/clamp already present in 4153+). This
  prevents a drawmethod out-of-bounds crash when a weapon pickup/model switch
  enters a form whose current animation is shorter (reproduced with Night
  Slashers X 2021-09-15 on 3711 when switching to the axe form while idle).
  All 7 listed weapon items and the F1 menu path were verified on that copy
  through runtime engine state only; no locked pak was unpacked or modified.
* `--cheat-status` now also records `mp`, `max_mp`, `cheat_special`,
  `weapon_slot`, `weapon_model`, `weapon_item`, `weapon_index`, `weapent` and
  `weapon_ammo`.

## 6330-LNS synthetic mod crash and in-game unlimited ammo (unreleased)

* **6330-LNS synthetic mod access violation fixed.** Quick loading kept only
  `select`/`waiting` animations; a player model with neither (such as the
  synthetic gameplay-test mod) was loaded with no animations and the select
  screen entity dereferenced a NULL animation in the `check_edge` gravity
  update. Models without those animations now load in full; real LNS
  models with `select`/`waiting` still use quick loading. The LNS select screen
  also accepts Start for automated runs, so the gameplay test leaves the select
  screen and reaches the level.
* **Infinite Ammo in the in-game cheat menu** for all 9 main engines, alongside
  Infinite Lives, Credits and Health. It shares the same engine state as the
  other menu cheats; `--cheat-ammo` and `cheat_ammo=on` are unchanged. The
  7555/7735/8025 `global_config_cheats` values also accept `ammo_active` and
  `ammo_menu`.

## Game database lookup (unreleased)
* `romsetbor_gamedb.txt` beside the program or libretro core recognises games
  from the game database by total size and full SHA-256 (split paks by the
  concatenated part digests), after the known-game table and before LNS and
  normal detection. The log says `Game recognised: <name> (game database,
  engine <id>)`.
* Hashes are cached in the save folder by path, size and modification time;
  files over 500 MB log a line before hashing.
* `tools/gen_game_lookup.py` builds the lookup file from the game database
  atomically, keeping only entries with a Working engine present in
  `engine_table.h` (including alternate fingerprints).
* `--no-known-games` / `known_games=off` disables it too. A remembered
  save-states answer now wins over `known_games.txt` as well as the built-in
  table, matching the documented precedence.

# Changes in RomsetBOR

Everything below happened after the FartsBOR fork, newest first within each
group.

## Saves beside the game (unreleased)

* **`--saves-with-game`** (also `saves_with_game=on` in `romsetbor.ini`, off
  by default, standalone program only): when a game is a loose `.pak` (also a
  split `.pak` + `.pak.001`), the engine's per-game files are kept next to the
  pak and named after it (`My Game.pak` gives `My Game.sav`, `My Game.hi`,
  `My Game.cfg`, script saves and `My Game.state_slot_01.rbst`). Shared
  settings, controls, logs, caches, captures and `default.cfg` stay in the
  normal `OpenBOR/<engine>/` folders.
* On first use, a file that does not exist next to the game but does exist in
  the normal `Saves` folder for the current engine is copied beside the game.
  Nothing in the normal folder is moved or deleted, and an existing file
  beside the game is never overwritten by the copy. If the game folder is not
  writable, saves fall back to the normal `Saves` folder and one line is
  logged.
* `My Game.saveinfo` records the engine that wrote the files. If another
  engine starts the game, its existing save files are first copied to
  `<file>.<old engine>.bak` (an already existing `.bak` is never overwritten),
  the record is updated, a line is logged and a short on-screen notice is
  shown. Folders, ZIP games and the libretro cores keep the normal behaviour.
  Capture, gameplay-test and macro-test runs write nothing next to the game.

## RomsetBOR 1.0 beta 9 (2026-12-26)

* **Version / updater**: release label **1.0 beta 9**, tag `v1.0-beta9`
  (semver `1.0.0-beta.9`). Save states from earlier builds do not load.
* `--extract-info` reads the split LNS pak (version `0x00010100`, `.pak` +
  `.pak.001`). An info file written by hand (empty `pak_sha256`) is never
  overwritten.

* `--unlock-secrets` on an LNS game now writes what the game's own unlocks ask
  for into its `.sav` when the engine starts: the file is created if missing,
  otherwise only the clear count is raised (never lowered) after a copy to
  `.sav.bak` (`.bak2`, ...; earlier copies are kept). Capture runs write
  nothing (they raise the count in memory only). Standalone program only; the libretro cores have no such option.
* The Final Fight LNS games on the 6330 engines no longer stall with
  `--unlock-secrets` (every model file was read again each frame).
* A split Final Fight LNS pak (`.pak` + `.pak.001`) loads.
* `--unlock-secrets` also writes the save for other games whose playable
  characters are locked by the clear count. Games that lock only modes, enemies
  or nothing get no save, as before. A save of another version is left alone.

## RomsetBOR 1.0 beta 8 (2026-12-25)

* **Version / updater**: release label **1.0 beta 8**, tag `v1.0-beta8`
  (semver `1.0.0-beta.8`).

* **Engine 6330 in the standard program** and a new engine **6330-LNS**, built
  from [gonzalomvp/openbor](https://github.com/gonzalomvp/openbor)
  `v6330-fflns` (BSD-3), in both programs. `engine=auto` picks 6330-LNS for
  games that use `selectcol` and for the four LNS entries of the known-game
  table. It loads select-screen characters partially and reloads them at spawn.
* **Large games**: the 64-bit standalone arena limit is now 4 GiB. Save states
  from earlier builds do not load.

## RomsetBOR 1.0 beta 7 (2026-12-24)

* **Version / updater**: release label **1.0 beta 7**, tag `v1.0-beta7`
  (semver `1.0.0-beta.7`). The self-updater ranks beta 7 newer than beta 6 and
  never picks a libretro zip or another platform's zip as the program update.
* **Faster loading of big games**: faster sprite name lookup, sprite clipping
  and encoding, and a faster memory allocator. All engines.
* **Crash and freeze fixes**: long save-folder path at start (builds
  4432-6212); out-of-range values from scripts, models and levels (table
  indexes, entity types, alpha, numbered animations, sprite numbers, weapon
  lists); unknown names in `allowselect`; 3711 freeing 65535 or more sprites;
  builds 7530/7555/7735 accept `@script` before the first animation.
* **Engine fixes adapted from
  [gonzalomvp/openbor](https://github.com/gonzalomvp/openbor)** (BSD-3):
  player projectiles give points to the right player, half a pixel of
  tolerance at screen edges, and correct draw order and mirror reflections.
* **Game info after renaming a data folder**: `--extract-info` now extracts the
  game again when its `_Data\<Game>` folder was renamed, so the file no longer
  keeps the old paths. Older caches are only rebuilt if their paths are wrong.
* **8025 / 8025_webm: `translate`, `loadtranslation`, `loadfont`**: script
  functions of a private extension of OpenBOR 4.0 build 8028 that Open Galaxy
  uses; it stopped with "can't find function 'translate'". `loadfont` returns 0
  for an index or flags out of range. Scripts' own functions of the same names
  still come first.
* **Old widescreen leftovers in `data/video.txt`**: `scenes`, `backgrounds`,
  `levels` and `models` lines that name nothing in the game are now ignored (and
  logged) instead of stopping with "Error loading level list" (Battle Arena
  Toshinden Origin). Lines that name existing files work as before. All engines;
  test: `test/test_video_paths.py`.
* **Gameplay test / auto-capture**: when the normal routine stalls, the test
  player closes the pause menu, searches the level (enemies, exits, jumps,
  other lanes), advances in-level cutscenes and dialogue, and leaves a
  training-only game mode for the next one. Standing dummies that can neither
  move nor attack no longer count as a fight,
  even when the player hits them. New option
  `--explore-extra-seconds` (default 0). Normal play is unaffected.
* **Reviewed move names survive `--extract-info`**: corrections are kept in a
  built-in table (and an optional `reviewed_names.txt`) and applied after every
  build of a game info file. See `docs/reviewed-names.md`.
* Fixed: game info files containing an escaped tab or line break (`\t`, `\n`)
  could not be read back (no move list; rebuilt on every `--extract-info`).

## RomsetBOR 1.0 beta 6 (2026-12-22)

* **Version / updater**: release label **1.0 beta 6**, tag `v1.0-beta6`
  (semver `1.0.0-beta.6`; 1.0 beta 5 was skipped). The self-updater ranks
  beta 6 newer than beta 4.
* Save states no longer overwrite each other between games; every game has its
  own ten slots. Standalone `.pak` slots are keyed by pak content, so a renamed
  or moved `.pak` keeps them; unpacked folders and ZIP games are keyed by path
  (a moved folder starts empty). RetroArch states are also tied to the game
  path and save folder. Save states from older versions do not load; in-game
  saves and high scores are kept.
* Save states work on all 43 engines, during WebM videos on 8025_webm, and in
  the libretro cores on Windows x64/Linux x64 (RetroArch: no rewind, run-ahead
  or netplay; put the core in RetroArch's `cores/` and the .info in `info/`;
  real RetroArch tested on Linux x64 only; report problems).
* Known games are recognised even when renamed (content match, never the
  name); explicit engine choice still wins.
* Gamepad shortcuts with defaults and remapping, fast-forward, the F1 Move
  list page, named macro labels, strict real gameplay capture, faster start of
  big paks, paks over 2 GB and names with special characters.
* The save-state question now only matters if an engine cannot save states;
  all 43 builds support save states today.
* Windows x64 packages were rebuilt and tested; other platforms are CI-built
  BETA.

## Save states during WebM video (unreleased)

* `8025_webm`: save and load states (standalone `F5`/`F7` and the libretro core)
  now work while a WebM video plays, including intro videos, looping level
  videos and several at once. The state records each video's file, position,
  volume and repeat setting. Loading or rewinding stops the decoders, restores
  the engine, and restarts the video at the saved position.
* Picture and sound restart from the nearest earlier key frame, so a short jump
  or pause is possible; sound stays in step with the picture after it settles.
  A missing video file leaves the game running; a video without a seek index is
  read from the start and frames before the saved position are skipped.
* Rewind history is not recorded while a looping video plays: rewinding from
  inside a looping level video goes back only to history from before the loop
  started (or is unavailable), never into the middle of decoder threads. Rewind
  across the end of a non-looping video replays it.
* Limits: same build only. Standalone `.pak` slots follow pak content (a
  renamed or moved `.pak` keeps its slots); unpacked folders and ZIP games are
  keyed by path, and changing `--save-dir` uses another save folder's slots.
  RetroArch states are tied to the same core build, engine, game full path and
  save folder; libretro save states are Windows x64 and Linux x86_64 only, with
  no rewind, run-ahead or netplay.
* Tested on real Windows with real WebM games: Streets Of Rage X V36 (intro
  save/load, load after restart, skip, rewind), Power Rangers It's Morphin'
  Time (gameplay save/load), Legend Of The Double Dragon V1.5 (video scene and
  a level with a WebM background), plus the synthetic WebM test mod through
  the Windows libretro test host (picture and sound in step after loading).

## Save states in the libretro cores (unreleased)

* RetroArch's Save State and Load State now work on Windows x64 and Linux
  x86_64, on all 7 engines of the standard core and all 43 of the full core,
  including after closing and reopening RetroArch. On 8025_webm they also work
  while a video plays (see the entry above).
* A state loads only with the same core build, engine, game file location and
  save folder. Anything else, and damaged files, are refused with a message.
* Rewind, run-ahead and netplay are not supported.
* Put the new `.info` files in RetroArch's `info/` folder and the cores in
  `cores/`; the release scripts and CI package the `.info` files next to the
  cores in the zip.
* The cores are now linked to load at a fixed address (Windows x64 and Linux
  x86_64 only; macOS, ARM and Android report no save states).
* Tested with small test games on real Windows (all 7 and all 43 engines),
  Linux and Wine; also real games on the seven main engines including a
  386 MB pak (Streets Of Rage X V36, 848 MB state).

## Save states on every build (unreleased)

* **Save states and rewind on the other 35 engines** of `romsetbor_full.exe`
  (4432-7530): F5/F6/F7, the F1 menu entries and `--rewind` now work on all 43
  builds. They use the same files, slots and safety checks as the main engines.
* An engine finds its own memory between two marker objects, so no new program
  sections are used.
* Open pak files are reopened at their saved position when a state is loaded
  after a restart.
* Not added for these engines: trophies, cheats and the other main-build extras.
* Tested on real Windows with one real small game per engine (Bleach, all
  35); other games were not tried on these engines.

## Known-game table (unreleased)

* With engine `auto`, a `.pak` that was already tested is recognised by its
  content (size and directory table, never the name) and started with the
  tested engine. An explicit choice still wins; everything else is detected as
  before. `--no-known-games` / `known_games=off` switches it off;
  `known_games.txt` adds or overrides entries; `--detect-build` reports a match
  in a new `known_game` member.
* The table is not used when it would hide saved games, high scores or save
  states made under another engine.
* New `tools/gen_known_games.py` builds the table from test results with a
  confirmed real fight. The table in this change is empty until it is run.
* One new log line per load: `Engine choice: <engine> (<reason>).`
* Details: `docs/known-games.md`.

## Save-state slot fixes (unreleased)

* Save states (F5/F7) from this version will not load after updating. In-game
  saves and high scores are kept.
* Every game now has its own ten save-state slots
  (`Saves/states/<name>-<key>/`). Before, all games on one engine shared them,
  so saving in one game overwrote another's state. 8025 and 8025_webm no longer
  share slots either.
* Old `Saves/state_slot_NN.rbst` files are copied into the game's folder when
  that game loads an empty slot. They are never changed or deleted.
* A save is written to a temporary file first, so a failed save keeps the
  previous one.
* Holding rewind on an engine without save states now says so; before, the game
  froze.
* Linux: loading a state after restarting the program no longer crashes with
  "stack smashing detected".

## Save states question

* When the engine about to be used cannot do save states and another suitable
  engine can, the standalone program now asks "Do you want save states for this
  game?" before loading. The answer is remembered per game and counts as your
  engine choice.
* F1 options: `Save-state question` (Ask / Always prefer / Never ask) and
  `Reset save-state choices`. Config key `save_state_question`, option
  `--save-state-question`.
* Never asked for an explicitly chosen engine, or in capture, gameplay-test,
  attract, replay, netplay, macro-test, detect-build or hidden runs.
* libretro cores: new core option `openbor_prefer_save_states` (off by
  default).
* The F1 options title is shorter, and the move-list box no longer runs off the
  screen.

## Gamepad shortcuts

* Every function key (F1-F7, F9, F11, F12, Tab, Backspace, Esc) can be used
  from a gamepad: hold Back and press another button. Load state and quit need a
  short hold.
* New F1 page `Gamepad shortcuts` to change them, per pad type or for all pads;
  config keys `pad_*` in `romsetbor.ini`.
* The F1 menu can be driven with a pad.
* Back alone still reaches the game, as a short press when released.
* Back+Start held now quits even without `--quick-exit`; with it, the hold is
  1.5 s instead of 2 s.
* Off in netplay, attract, replay, capture and test runs. libretro unchanged.

## RomsetBOR 1.0 beta 4 - strict real-fight gameplay test/capture and recheck (2026-12-22)

* **Strict real-fight detection (test AND capture)**: `common/fb_state.h`
  and `common/fb_state_impl.h` now report `level_playable`, `level_menu`,
  `level_intro`, `level_worldmap`, `level_training`, `level_entry_type`,
  `input_active`, `input_response`, `enemies_visible` and `real_fight`.
  Title/menu/select/char-select/options/intro/cutscene/credits/world-map levels
  built as ordinary levels are classified from level/branch/entry-type/set
  names (including `data/levels/intro.txt`); tutorial/training/practice/how-to
  levels are flagged separately. A player must actually move/change animation
  in response to pressed input on the level (not merely exist with
  `disablekeys==0`), HUD/life bar must be visible on a playable level, and a
  live `TYPE_ENEMY` needs a drawable sprite (`animation->sprite[animpos]` valid,
  not `frame none`) inside the camera bounds. Capture/gameplay test require the
  full predicate continuously for 60 frames (1 s); `level->type 2`, scene and
  textbox are excluded.
* **Suffering in Me root cause fixed**: its `data/levels/intro.txt` title level
  spawned `Panels` artwork and a scripted invisible `Fake` enemy (`type enemy`,
  `frame none`, `@cmd killme`) with `skipselect Michael`; old detection counted
  those 3 entities and the old `--gameplay-test` only checked
  `state==3 && entities>0`, so it captured the title artwork. Now `intro.txt`
  is an intro level, `Fake` is not a visible live enemy, and capture/test reach
  the real stage `data/levels/dark_alley.txt` (HUD + 3 visible enemies).
  The Beast Within (`data/Story/Tutorial.txt`, tutorial, no visible fighting
  enemy) is flagged `training_only`/`tutorial_seen`, not normal gameplay.
* **Gameplay test result**: `standalone/gameplay_test.c/.h` uses the strict
  predicate and reports separately `load_ok`, `reached_level`, `real_fight`
  (also `reached_gameplay` for existing consumers), `gameplay_seconds`,
  `time_to_first_fight_ms` (from test start, -1 if none), `training_only`,
  `tutorial_seen`; existing fields are kept and new fields are optional.
  `Gameplay OK` now means a confirmed strict real fight (not 30 s of any
  level); tutorial/training-only stays `Loads, gameplay not verified` (never
  `Broken`). New optional `--gameplay-stop-after-fight <sec>` ends early after
  a sustained fight lasts that many seconds total (0 = immediately).
* **Capture**: rejection reasons name menu/intro/world-map/tutorial level,
  missing input response, invisible/absent enemy, etc.; rejected gameplay
  captures write a diagnostic `gameplay_rejected.png`; accepted gameplay JSON
  adds optional `time_to_first_fight_ms`, `tutorial_seen`, `training_only`.
  Auto-play skips title/menu/intro levels, walks on world-map stages and plays
  tutorial levels.
* **Validation**: 24 inspected screenshots (21 old `newgames_1222` captures +
  3 known title/stage screenshots, plus inspected new accepted captures):
  **16/16 normal real-play accepted (0 false rejects), 0 title/menu/intro
  false accepts**; training-mode shots (ProjectFGC, SuperheroesDemo) are
  flagged training-only; Beast Within tutorial and Super Karate Kid intro are
  rejected. Full table `<work dir>/realfight_validation_report.md`.
* **All-library recheck** (`realfight_1222`): all 543 root paks in
  `<game library root>` plus `The Suffering in Me Beta
  demo.pak` on their current cached engine (max 4 workers, 240 s timeout,
  hidden desktop, dummy audio, keep-awake; sweep **474** confirmed then +3
  specials fixed to **477/544**, after correcting 2 LNS 6330 games via
  `romsetbor_full.exe` and Guardians via cached 6391). Old test DB/cache
  counted **538** games as playing; **65** had no confirmed real fight in the
  sweep. Every one was re-run longer (45 s on cached engine) and on up to two
  other main engines (25 s) plus screenshot capture: **6** confirmed after the
  longer/other-engine rerun, **59** stay **unconfirmed (not broken)**, with a
  screenshot/diagnostic path for each (table in `realfight_1222\report.md`).
  **17** tutorial/training-only games are flagged separately. 6 user-marked
  `NotTested` cache games without DB records remain absent from the test DB.
* **Engine proposal rewrite (time_to_first_fight, 3 runs median)**: from 361
  cache games with 2+ passing engines within 2 log points (268 automatic
  engine, 93 manual engine choices kept), timing covered 85 automatic-engine
  games / 170 game-engine pairs (current cached engine + strongest eligible
  alternative, 3 runs median; confirmed sweep run reused as one current run;
  manual, current-unconfirmed and prior-difference <=100 ms games were not
  retimed). Proposed 55 changes in `realfight_1222\proposal.json` (top-level
  `recommendations`, entries `game/current/proposed/saving_ms/flags`; accepted
  by `romset-cli openbor apply-engine-recommendations --dry-run`: 55 entries,
  47 ready / 44333 ms, 8 blocked) and `proposal.md`: honest timed-subset total
  saving **44.93 s**, median **45 ms**, 35/55 changes <100 ms noise, top 3
  games account for 28.8 s/64%. No engine choice/config/Studio setting changed.
* **DB/cache/docs**: backups under `realfight_1222\backups\...`; cache 605 ->
  605 records (544 touched, 59 user marks preserved, manual fields unchanged);
  both test-DB copies identical, 542 -> 542 records (538 updated, 6
  not-present untouched), optional strict fields added inside gameplay objects
  (installed Studio ignores unknown fields). `docs/TESTED-GAMES.md` regenerated
  with `--sweep-results followups_1219\cheat_sweep_results_all.jsonl`: **542
  games, 483 strict `Gameplay OK`, 272 pass all tests, 270 other**, cheats
  preserved (lives 454, credits 450, health 335, one-hit 356, unlock 25,
  start-as 74). Docs updated: `docs/real-gameplay-capture.md`,
  `docs/ROMSETBOR_OPTIONS.md`, `README.md`, `QUICKSTART.txt`.
* **Build/install/tests**: zero-warning rebuilds of `romsetbor.exe`,
  `romsetbor_full.exe`, both libretro DLLs (logs
  `realfight_1222\build\main_standalone.log`, `main_dll.log`,
  `full_standalone.log`, `full_dll.log`); installed to
  `<installed RomsetBOR folder>` after backup
  `backups\realfight_20261222_103954` (see `realfight_1222\install.log`).
  Strict 15-game regression suite (Dungeon Magic `6391` replacing tutorial-first
  TMNT Rescue Palooza in the old 15 list) **15/15**; full old 15 list **14/15**
  with TMNT Rescue Palooza now honestly flagged tutorial/training-only.
  Save-state round-trip `same=True restart=True`, macro test 18 specials
  recognized, fast-forward 2x/4x/8x ratio 1.0 baseline + blocked in gameplay-test
  without allow flag, F1 Move list page `info=1 chars=11 lines=6`; all pass.
  Local commit only (emperorgr, no push).

## RomsetBOR 1.0 beta 4 - game info fixes (2026-12-22)

* **Portable document helper**: new stdlib-only
  `tools/gameinfo_doc_helper.py` converts PDF (Flate/object streams/
  ToUnicode CMaps; OCR of scanned page images through Tesseract), DOCX, HTML,
  RTF, extensionless/plain text for `--extract-info`. Missing
  Python/helper/Tesseract skips gracefully with a recorded reason; launch is
  hidden with per-file and per-game timeouts. The helper is installed under
  `tools/` beside the emulator.
* **Document parsing**: extracts `INPUT - NAME`, `INPUT: NAME`, prose
  `Press Down,Forward,Punch`, HOWTO tables/columns, multilingual move lists;
  excludes changelogs/version history/logs/credits/controls-only prose;
  never invents names; ambiguous/conflicting/unmatched moves stay
  `needs_check:true` (conflicts keep extra documented names as `doc:N`).
  Restricted to move-bearing documents/sections; generated animation-sheet
  PDFs (Mixmasters' 16 `* Moves.pdf`) are detected and skipped.
* **Strict `_Data` folder -> pak linkage**: normalized version spellings
  (`V0.67` = `Ver. 0.67`, `v`/`Ver.`) require an exact normalized match;
  fuzzy prefix attachment was removed. Wrongly attached data was removed
  from affected `info.json` files (Power Rangers demo, Sega Brawlers 7.15,
  controls/changelog junk, Mixmasters version, etc.); unmatched folders stay
  unlinked and are reported. Loose move-list PDFs/DOCX/HTML/RTF/txt match by
  long normalized pak-name prefix (Mighty Final Fight, Resident Evil,
  World Heroes).
* **Tall/image OCR**: native OCR uses Tesseract TSV column reconstruction,
  keyword-based column splitting, 2x bilinear grayscale tiling for tall
  move-list images, multilingual filename hints (`como se juega`,
  `controles`, `movimientos`, `comandi`, `mosse`, ...) and skips art assets
  (`images/chars`, helpers, brand, css, screenshots, arrows, backgrounds,
  covers/logos); non-movelist images need >=3 parsed moves.
* **Coverage/verification**: all 64 `_Data` entries audited against the
  installed binary: **11 entries yield 677 `_Data` move entries (587 unique
  names; 460 `needs_check`)** — Avengers 229, Godzilla 117, Knights 107,
  Art of Fighting Ex 50, Dungeon Magic 44, D&D 39, Real Bout 34, Resident
  Evil 20, Mighty Final Fight 18, World Heroes 8 per pak (16 total, 4
  unique), Masters of the Universe 3 — and **53 entries end with a stated
  reason** (controls/readme/changelog only, logs-only Batman, orphan
  Helluva demo, unlinked Power Rangers/Sega Brawlers versions, generated
  Mixmasters sheets, scanned Golden Axe manual, etc.). Full per-entry
  before/after table and 10-game manual precision/recall report are in
  `<work dir>`
  (`before_after_64.md/.csv`, `manual_compare_10.md`, `after_analysis.txt`).
  Manual compare highlights: text lists 97-100% precision / 94-98% recall
  (Dungeon Magic, Real Bout), HTML Avengers 100% name-text precision /
  82.5% recall, PDFs Resident Evil 100%/100% and Mighty 100%/90%, Godzilla
  OCR ~96% precision / ~85% recall (4 noisy/prefix names flagged,
  ~13 moves missed), World Heroes unique-name 4/4 with partial attribution
  (14/16 `needs_check`), Mixmasters 0 invented names.
* **Targeted re-run**: 66/66 existing target paks rebuilt ok (165.0 s) plus
  missing `Li Chiamavano Bulldozer v2.0` cache invalidated/skipped (`info`
  left untouched); 457 non-target `info.json` hashes byte-identical (0
  changed), all targeted `info.json`/cache metadata backed up under
  `gameinfo_fixes_1221/info_before/`. Zero-warning rebuilds of
  `romsetbor.exe`, `romsetbor_full.exe`, both libretro DLLs; installed to
  `<installed RomsetBOR folder>` after backup (latest
  `backups\gameinfo_fixes_20261222_010930`, plus earlier backups). `docs/gameinfo.md`
  updated (schema v1/slug/CLI unchanged, `user.json` read-only).
* **Regression checks (installed executable)**: 15/15 15-game standalone
  gameplay regression `Gameplay OK`; F1 Move list page
  (`info=1 chars=12 lines=5`), macro label/user override
  (`Tornado Swing Override`, `recognized:true`), save-state round-trip
  (`same=True restart=True`), gameplay capture (`gameplay.png` accepted),
  and fast-forward automation test (2x/4x/8x events, blocked without
  `--fast-forward-allow-automation`, enabled with it) all unaffected; logs
  in `gameinfo_fixes_1221/`.

## RomsetBOR 1.0 beta 4 - game info extractor, F1 Move list page, macro labels (2026-12-21)

* **`--extract-info` / `--extract-info-all`**: new read-only game-info
  extractor (`standalone/gameinfo_extract.c`, `standalone/gameinfo_ocr.c`,
  `common/gameinfo.c`) writing one JSON per OpenBOR game
  (`<cache_key>.info.json` schema v1 at
  `<data dir>/gameinfo`). `cache_key` is the slugified
  key from `RomsetStudio.openborcompat` (documented exactly in
  `docs/gameinfo.md`). Extracts playable `type player` models and
  `com ... freespecialN` moves from the pak (shared token parser
  `common/move_input.h`, also used by `common/fb_macros_impl.h`), decodes
  `_Data\<Game>` text documents (UTF-8/UTF-16/CP1252/CP1253/CP1251),
  detects controls/descriptions/notes/character headings, OCRs JPG/PNG/GIF
  images with Tesseract (hidden; GIF all frames composited, adaptive OCR
  sampling for long animations; upscale + Otsu threshold), matches
  documented move names to pak moves by character + normalised input
  (arrows, `QCF`, numpad `236`, multilingual direction/button words,
  `+` chords), records unmatched named moves as `doc:N` with
  `needs_check:true`, and classifies images as `movelist`/`cover`/`other`.
  Progress lines `{"done":n,"total":m,"game":"..."}` are printed on stdout
  for `--extract-info-all`; optional `--stats-csv` writes a per-game CSV.
  Cache metadata (`<out>/.gameinfo_cache/<key>.json`) stores sha256 + pak
  size/mtime + `_Data` mtime so re-runs avoid re-hashing 71 GB and skip
  unchanged games. Reads `<cache_key>.user.json` but never writes it.
* **In-game F1 Move list page**: the standalone F1 options overlay gained a
  **Move list** entry (scrollable page; characters and moves from
  `user.json` > `info.json`, `?` for `needs_check`, Left/Right switches
  characters, Up/Down/PgUp/PgDn/Home/End scroll, Esc returns to options,
  F1 resumes; still pauses the game). Without an info file the page falls
  back to the pak-only engine move list. `--gameinfo-dir` / config
  `gameinfo_dir` / `ROMSETBOR_GAMEINFO_DIR` select the info directory; the
  installed layout `data\emulators\romsetbor` resolves `../../gameinfo`
  automatically.
* **Macros use named moves**: `<game>.macros.json` / `--macros` entries
  without an explicit `name` resolve their label from the game info
  (`user.json` > `info.json` > `auto_label`) by character + input sequence;
  `gameinfo` + `game_key` env vars are set by the standalone host and the
  libretro layer. Explicit macro names still win.
* **Docs/fixtures**: `docs/gameinfo.md` (schema, exact slug rule, CLI,
  caching, OCR/encoding behaviour, in-game/macro integration),
  `docs/gameinfo-examples/` (3 real extraction samples + 1 user.json
  fixture), updated `docs/ROMSETBOR_OPTIONS.md` and `docs/macros.md`.
* **Verification**: zero-warning rebuilds of `romsetbor.exe`, `romsetbor_full.exe`,
  both libretro DLLs (logs in
  `<work dir>`), installed to
  `<installed RomsetBOR folder>` after backup
  (`backups\gameinfo_20261221_223812`). `--extract-info-all` over the
  524-pak library: **522 ok, 2 failed** (`Infection`, `Night Slashers X`:
  unsupported SPAK/encrypted container), **5242 playable characters**,
  **24308 moves**, **855 named moves** (343 from text/docs, 512 from OCR/
  images; 176 matched directly to pak `com` moves, 679 documented `doc:N`
  with `needs_check`), **686 needs_check**, 870/870 images OCR-attempted
  (190 classified `movelist`), 4509 sampled OCR frames (3374 non-empty),
  71 notes; 0 schema errors. Per-game CSV and stdout progress log saved
  alongside. 15/15 15-game standalone regression used the installed
  executable; macro label/user-override (`--macro-test`, `special
  recognized:true`), F1 Move list page (`info=1 chars=12 lines=5`) and
  fast-forward quick check run. Ten-game manual OCR spot-check: clean
  move-set JPGs and large caption pages (D&D move-set, Final Fight
  Apocalypse, Knights of the Round) read many names recognisably (typical
  OCR typos, coloured arrow icons mostly not decoded, input sequences often
  `A`/needs_check); stylised pixel-font/animating GIF pages (Castlevania,
  Rage of the Wolves, Art of Fighting Remix, Dynasty Assassin, Tides, Real
  Bout howtoplay, Vendetta diagram) were mostly low accuracy/noisy `doc:N`
  entries, all flagged `needs_check:true`; text move lists (Dungeon Magic,
  Real Bout, Knights of the Round, World Heroes, etc.) matched cleanly.

## RomsetBOR 1.0 beta 4 - left-scroll / world-map capture fix (2026-12-21)

* **Capture info `scroll_left`**: `fb_capture_info` gained `scroll_left`, set
  by the engines when the loaded level uses `SCROLL_LEFT` (`direction left` or
  `leftright`). The auto-play bot now walks screen-left in those levels
  instead of holding Right against the right edge; this unblocks
  `Crime Buster v2.5` (`piers.txt`) and `Cowboys Unison` (`area1.txt`), whose
  first enemies only spawn after the level scrolls left.
* **Backtracking search and world-map navigation**: when no enemy is on screen
  and the player stops moving for ~1.5 s, auto-play flips direction and keeps
  sweeping depth with periodic Y/A/B attacks. On interactive world-map stages
  such as GI JOE's `World_Map` (`data/levels/world.txt`) the bot now reaches
  and triggers the mission markers instead of stalling at the map edge.
* **Sustained-fight detection**: capture considers gameplay real only after
  60 consecutive gameplay-ready frames (one second) with an enemy on screen;
  the fight counter resets when no enemy is on screen. Transient timer/helper
  enemies (GI JOE's world-map `delay` model) no longer trigger a false
  gameplay detection or start the video snap early. Auto-clip gameplay starts
  only after the same sustained detection.
* **Verification**: zero-warning rebuilds of `romsetbor.exe`,
  `romsetbor_full.exe`, both libretro core DLLs and installer copied to
  `<installed RomsetBOR folder>` after backing up the
  previous install (`romsetbor_backup_2026-12-21_023607`); 15/15 15-game
  standalone regression (`Gameplay OK`); real gameplay captures accepted for
  Crime Buster v2.5 (3711), Cowboys Unison (6391/7735) and GI JOE (8025) and
  all 27 new games.

## RomsetBOR 1.0 beta 4 - fast-forward button phase (2026-12-20)

* **Standalone fast-forward**: hold `Tab` (default; `--fast-forward-key`,
  config `fast_forward_key`, or any player's `fast_forward=` gamepad/button
  binding in `romsetbor_controls.ini`) to run at **2x / 4x / 8x** speed
  (default 4x). Speed is selected with `--fast-forward-speed <2|4|8>` (alias
  `--ff-speed`, config `fast_forward_speed`) or cycled live in the F1 options
  menu (`Fast-forward speed: Nx` with Enter/Left/Right). `--fast-forward-toggle`
  (alias `--ff-toggle`) toggles on press instead of holding. It works in
  menus, cutscenes and gameplay, and has no effect when the key/binding is not
  active. While active, audio is muted, intermediate frames are skipped for
  presentation, and a top-right double-triangle `>> Nx` indicator is drawn.
  F1 and rewind turn fast-forward off; rewind/save-state/macro frame paths are
  unchanged.
* **Automation/replay guards**: fast-forward is disabled by default during
  capture (`--auto-capture`, `--auto-clip`), video recording (F9), gameplay
  tests (`--gameplay-test`), attract/title auto-clip, recorded replay/demo
  playback (`A_REC_PLAY`) and netplay, plus the `--netplay` / `--attract` /
  `--replay` (or `ROMSETBOR_NETPLAY` / `ROMSETBOR_ATTRACT` / `ROMSETBOR_REPLAY`)
  mode guards. `--fast-forward-allow-automation` (aliases
  `--ff-allow-automation`, `--allow-fast-forward`) explicitly overrides the
  guards.
* **Libretro cores**: new core options `openbor_fast_forward`
  (`disabled` default, `R2`, `L2`, `R3`, `L3`, `Select+Start`),
  `openbor_fast_forward_mode` (`hold`/`toggle`),
  `openbor_fast_forward_speed` (`4x`/`2x`/`8x`) and
  `openbor_fast_forward_allow_automation` (`disabled` default). A selected
  gamepad button runs 2/4/8 engine ticks per `retro_run()`, outputs silence to
  the audio callback and sends a UTF-8 `▶▶ Nx` message. The core respects the
  frontend's own fast-forward via `RETRO_ENVIRONMENT_GET_FASTFORWARDING`
  (RetroArch's Tab/hotkey): when the frontend is fast-forwarding the core
  runs exactly one tick per call and never multiplies on top of it. Core-side
  fast-forward is disabled in netplay (`GET_NETPLAY_CLIENT_INDEX`), capture
  mode and engine replay playback unless automation is explicitly enabled.
  Default core options leave normal play unchanged.
* **Feature checks (hidden window, `SDL_AUDIODRIVER=dummy`, keep-awake, S:
  read-only)**: clean zero-warning rebuild of all four Windows targets
  (`romsetbor.exe`, `romsetbor_full.exe`, `romsetbor_libretro.dll`,
  `romsetbor_full_libretro.dll`, plus updater); 15/15 standalone/libretro
  feature tests (CLI alias, toggle, netplay/attract/replay/gameplay-test/
  capture guards, allow-automation override, libretro default unchanged,
  core-side 4x/8x/toggle, muted audio RMS 0 during active calls, `▶▶ Nx`
  message, frontend fast-forward respected without double speed, netplay
  block/allow); 15/15 15-game gameplay regression (`Gameplay OK`, all 7 main
  engines); save states on 7 games across the 7 main engines including
  8025_webm (same-process + restart hash match, host clock format v2) 7/7;
  rewind hold/restore roundtrip hash matched the earlier frame; macro smoke
  18 recognised specials; real-gameplay capture smoke accepted `gameplay.png`
  + 2 s clip with reasons.
* **Measured frame advance rate** (standalone, `--skip-intro --auto-start`,
  120-frame baseline then 240-frame segments at each speed; engine frames per
  host frame was exactly **4.0x / 2.0x / 8.0x** in every game, wall-clock
  measured x in parentheses):
  * 3711 Balance Of Power: baseline 1.0x, 4x 4.0x (4.18), 2x 2.0x (2.00), 8x 8.0x (8.00)
  * 4153 Golden Axe Myth: baseline 1.0x, 4x 4.0x (4.15), 2x 2.0x (2.00), 8x 8.0x (8.02)
  * 6391 Batman Vs TMNT: baseline 1.0x, 4x 4.0x (4.24), 2x 2.0x (2.00), 8x 8.0x (7.99)
  * 7555 Beast And Blanka: baseline 1.0x, 4x 4.0x (4.22), 2x 2.0x (2.00), 8x 8.0x (7.98)
  * 7735 Alien Vs Predator: baseline 1.0x, 4x 4.0x (4.06), 2x 2.0x (2.00), 8x 8.0x (8.00)
  * 8025 Openfall: baseline 1.0x, 4x 4.0x (4.23), 2x 2.0x (2.01), 8x 8.0x (7.99)
  * 8025_webm Power Rangers: baseline 1.0x, 4x 4.0x (4.15), 2x 2.0x (2.00), 8x 8.0x (8.01)
  Installed to `<installed RomsetBOR folder>` after
  backing up the previous installation. Logs, scripts and JSON summaries are
  under `<work dir>`. Docs updated:
  `docs/ROMSETBOR_OPTIONS.md`, `CHANGES.md`, `README.md` (controls/options),
  `QUICKSTART.txt`.


## RomsetBOR 1.0 beta 4 — save-state reliability sweep (2026-12-20)

* **Broad save/load test (ROMSETBOR_STATE_TEST, hidden window, dummy audio,
  keep-awake)**: 51 jobs covering 40 distinct main-engine paks (3711: 6,
  4153: 6, 6391: 6, 7555: 6, 7735: 5, 8025: 5, 8025_webm: 6), 4 supported 6330
  paks including Final Fight LNS Ultimate V04.3 (2.7 GiB) and Napalm Hack
  (1.9 GiB), 4 read-only folder/ZIP cases (Balance of Power folder and
  pak-in-ZIP on 3711, Openfall folder on 8025, Pafman wrapper ZIP on 7735), and
  3 unsupported extra-engine cases (4453/4432/7530). Each case saves slot 1,
  hashes the frame/state/entities, loads in the same process, hashes again,
  restarts the process, loads/hashes again and keeps running to catch stale
  handles; S: paks/exes were never modified. Baseline pass rate: **33/48
  supported** (3711 5/8, 4153 4/6, 6391 6/6, 7555 5/6, 7735 4/6, 8025 2/6,
  8025_webm 5/6, 6330 2/4; 29/40 distinct main-engine paks), with 3/3
  unsupported engines already reporting refusal. After: **48/48 supported**
  (40/40 main + 4/4 6330 + 4/4 folder/ZIP) and **3/3 unsupported** clear
  on-screen refusals (51/51 total).
* **Root cause 1 — host virtual frame clock was not snapshotted**: the engine
  timer reads `libretro_virtual_usec()`. After loading at a different host
  frame, the first timer interval jumped and was clamped, skipping game ticks
  for one frame; restored states were self-consistent (same-process load and
  restart load matched each other) but differed from normal continuation
  (15 supported failures). State format **version 2** now records the host
  virtual frame clock and restores it on load and rewind, so the first
  post-load frame matches exactly. Version 1 states are refused cleanly as an
  unsupported format (also protects old heap/packfile-handle layouts).
* **Root cause 2 — DIRECT packfile file descriptors were stale after restart**:
  3711/4153/6330/6391/7555/7735 fixed handle arrays and 8025's dynamic handle
  table now record each handle's reopened path (and data offset), preserve the
  live process's descriptors for log/pak caches, reopen all active DIRECT
  handles at the saved read offset after a restore and close the previous
  session's descriptors. Music/Vorbis streams, script file reads and pak
  readers therefore continue across process restarts instead of reading stale
  handles (8025 handle records gained a path field; state format v2).
* **Root cause 3 — libc `rand()` state in 3711/4153**: the two old AI grab
  checks used the C runtime RNG whose state lives outside the engine arena.
  Replaced with an engine-local snapshot-covered LCG that matches the Windows
  CRT default-seed sequence (first value 41), so AI randomness is restored
  deterministically without altering macro/gameplay outcomes (macro smoke
  still reports the same 18 recognised specials). Other engines already used
  snapshot-covered `rand32()`.
* **Active WebM playback is now explicitly not supported**: 8025_webm checks
  for active movie channels, pending requests, live decoder workers or retired
  threads and refuses F5/F7/rewind with the on-screen/stderr message
  `Save states are not supported during active WebM video playback` before
  capturing or overwriting bytes. Verified with SORX V36 intro video (6
  refusals, no state file/crash) and Power Rangers (2 refusals during intro,
  then successful saves after playback). Extra engines without state hooks now
  report `Save states are not supported for engine <id>` on screen, stderr and
  trace.
* **Builds / verification**: clean zero-warning rebuild of main/full standalone
  (`romsetbor.exe`, `romsetbor_full.exe`, updater) and main/full libretro DLLs;
  51/51 save-state sweep after rebuild; 15/15 15-game gameplay regression
  (`Gameplay OK`, all 7 main engines); rewind hold/restore hash roundtrip;
  real-gameplay capture smoke accepted `gameplay.png` + clip with reasons;
  macro smoke 18 specials. Logs/summaries are under
  `<work dir>`. Installed to
  `<installed RomsetBOR folder>` after backing up the
  previous installation. S: library paks/exes stayed read-only; because
  `_Data` currently holds only sidecar art/docs (no playable loose trees or
  game ZIPs), the folder/ZIP cases were unpacked/zipped under the log workspace
  from read-only copies of S: paks. SORX V36's pre-existing auto-start script
  exception is unrelated to save states; its active-video refusal path was
  verified directly. Docs updated: `docs/savestates.md`,
  `docs/ROMSETBOR_OPTIONS.md`, `CHANGES.md`.

## RomsetBOR 1.0 beta 4 — real gameplay capture (2026-12-20)

* **Real gameplay detection (all 7 main engines + 6330)**: a frame only counts
  as gameplay when a normal/bonus level (`level->type` 0/1) is loaded with no
  scene or textbox active, a live controllable player entity and HUD/life bar
  are present, and at least one live enemy is on screen. Added
  `fb_engine_get_capture_info` (`common/fb_state.h`, `common/fb_state_impl.h`,
  glue hooks) and host support in `standalone/main.c`.
* **Auto-play until the fight**: Start/Attack skip logos, intros, text scenes,
  titles and menus; select picks the first character; normal levels walk
  forward and attack until an enemy is on screen. No fixed play time while
  progressing; `--capture-max-seconds <n>` (default 180, config
  `capture_max_seconds`) is the hard cap. Explicit `--capture-timeout` keeps
  its old total/game-over timeout behaviour.
* **Gameplay screenshot and video snap**: the screenshot is chosen ~1-2 s
  after the fight starts (best stable frame, several entities, rejects
  black/uniform/fade); `--auto-clip-gameplay` starts recording only in real
  gameplay, continues auto-play for N seconds, and stops before any game-over
  frame. `--capture-force-gameover` waits for the video snap to finish.
* **Capture-only god mode and no saves**: capture runs enable infinite
  lives/credits/health and suppress the engines' game, high-score, script and
  settings writes (`fb_capture_mode`); normal play and save states are
  unchanged.
* **`capture.json` reasons**: accepted slots record `reason`/`accepted_reason`
  with enemy count and level name (plus `enemies`/`enemies_onscreen` and
  `level`/`level_name` for gameplay); requested slots that fail are written
  with `accepted:false`, `status:"rejected"` and a detailed `reason` /
  `failure_reason`.
* **Docs**: new [docs/real-gameplay-capture.md](docs/real-gameplay-capture.md)
  and updated `docs/ROMSETBOR_OPTIONS.md`/README.
* **Verification**: zero-warning main/full standalone and DLL builds; 20/20
  real-gameplay capture runs across all 7 main engines (each produced an
  accepted `gameplay.png` with enemy count/level reason plus a 4 s H.264/AAC
  clip, and no Saves files were written); 15/15 gameplay regression; timeout,
  max-cap failure reasons, full five-slot capture, force-gameover on
  3711/4153/7735/8025/8025_webm, macros (18 recognised specials) and
  save-state round-trip hash match all pass. Screenshots, logs and JSON are
  under `<work dir>`.

## RomsetBOR 1.0 beta 4 — AnyBOR-inspired build routing and regression (2026-12-20)

* **AnyBOR-style build routing**: complete 3–5 digit `Build N` tags in logs,
  nearby executables and file/folder names are parsed even when that exact
  build is not in this core (including 5-digit builds and builds such as
  `Build 5926`). Declared builds are routed with the AnyBOR compatibility
  ranges and engine aliases where "nearest newer" would pick the wrong era:
  builds `6391–6412` → `6391` (the `6392`/`6412` test profiles are not
  bundled), `7531–7533` → `7530` (`7533` shares its sources), `7556` → `7555`
  (separate 7556 profile not bundled), aliases `4699/4701` → `4696`,
  `6203` → `6212`, `6240/6245` → `6238`, `6390` → `6391`, and builds newer
  than the newest bundled engine fall back to the newest available engine
  (`8025`, with the WebM variant when the pak has WebM/FAB content).
  `--auto-legacy` keeps the old rules.
* **Rule source**: AnyBOR-libretro was studied for build-number→profile
  routing, Auto detection, newest-anchor fallback and historical-profile
  compatibility ideas; no AnyBOR engine code (and nothing from engine 3400)
  was copied into RomsetBOR. The route table is local to `common/detect.c`
  and covered by `test/detect_route_test.c`.
* **Verification**: clean zero-warning builds of both standalones and both
  libretro DLLs; `detect_route_test` passes; detection regression on the
  library and the 20-game gameplay regression pass.

## RomsetBOR 1.0 beta 4 — startup/regression fixes (2026-12-20)

* **Lazy content hashing**: a `.pak` is no longer read end-to-end at startup
  just to compute the save-state identity; the FNV-1a content hash/size is
  computed only when a save state is saved or loaded (or rewind is enabled),
  and unpacked folders are hashed lazily the same way. Existing `.pak` save
  states keep the same hash and remain compatible.
* **Fast pak preparation**: valid `PACK`, `SPAK` and Streets of Rage X magic
  paks without a `<game.pak>.ini` transform/repair request return immediately
  after reading the 4-byte magic instead of loading and copying the whole file
  into memory. This fixes the 1.5 GiB preparation cap that rejected 1.9/2.7 GiB
  Final Fight LNS paks and removes the copy cost for every normal pak.
  Damaged-PACK repair and configured header/range/word-swap transforms still
  read, transform and cache as before.
* **64-bit file metadata**: Windows file size/mtime checks use `_stat64` in
  content resolution and detection, so paks over 2 GiB are found correctly.
* **Unicode Windows paths**: the standalone program recovers the real Unicode
  command line with `GetCommandLineW` and uses the 8.3 short path for existing
  non-ANSI paths, fixing launches when a game name contains characters outside
  the active ANSI code page (e.g. `Arcaders - The Beat´em Up` on CP1253).
* **Flattened SORX pak self-check**: engine glue now lets Streets of Rage X's
  `Paks/SORX.pak` header self-check find the active renamed/root-level pak.
* **Verification**: clean zero-warning builds of both standalones and both
  libretro DLLs; all 7 reported games reach gameplay; 20-game regression
  (including 1.1/1.4/1.9/2.7 GiB paks) passes 20/20; save-state save/load and
  pak repair/transforms still pass.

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
**1.0 beta 3** (2026-12-19), **1.0 beta 4** (2026-12-20) and
**1.0 beta 6** (2026-12-22; 1.0 beta 5 was skipped). The bundled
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
