# Known-game table

When a `.pak` has already been tested, RomsetBOR recognises it by its content
and starts it with the tested engine. The file name does not matter.

## Which engine is used

The first of these that applies:

1. your explicit choice: `--engine`, `engine=` in `romsetbor.ini`, the libretro
   "Engine version" option set to a specific engine, a `[ob<engine>]` tag in the
   file name, or `engine=` / `build=` in `<game>.pak.ini` (or an `.anybor` file);
2. a remembered save-states answer (`save_state_choices.txt`);
3. the known-game table (`known_games.txt`, then the built-in table);
4. the game database lookup (`romsetbor_gamedb.txt` beside the program or core);
5. LNS content detection and normal detection, as before.

One log line says which it was:

    [RomsetBOR] Engine choice: 4153 (known game).

The reasons are `user: engine option`, `user: file name tag`, `remembered
answer`, `known game`, `game database`, `LNS game content` and `detected` (this
includes a `<game>.pak.ini` setting, which detection reads).

Detection is used when:

* the tested engine is not in this build (`romsetbor.exe` has 7 engines,
  `romsetbor_full.exe` has 43);
* `--auto-legacy` is on and the tested engine is one of the extra engines;
* the tested engine cannot load the game (detection then runs as usual);
* another engine holds your saved progress for the game (see "Saves");
* the game is a loose folder or a ZIP;
* the file is not a standard `PACK` version 0 file (for example the alternative
  signature `1D 11 14 7F`), or is damaged.

To switch the table and the game database off: `--no-known-games`, or
`known_games=off` in `romsetbor.ini`. The libretro core has no option for
this; choose an engine, or add a `none` line to `known_games.txt`.

## Game database lookup

`romsetbor_gamedb.txt` beside `romsetbor.exe` (or beside the libretro core)
matches a `.pak` by its total size and full SHA-256. A split pak is matched by
its total size and the SHA-256 of the concatenated lowercase SHA-256 digests of
its parts (base `.pak` first, then `.001`, `.002`, ...). Files are hashed only
when a row has their total size. Results are cached in the save folder by path,
size and modification time. A hash over 500 MB is announced in the log first.
A match logs, for example:

    [RomsetBOR] Game recognised: Some Game (game database, engine 4153)

The lookup file is generated from the game database and its header is
`RBGDB1<TAB>generated=..<TAB>count=N`; each row is
`size<TAB>sha256<TAB>engine<TAB>name<TAB>part_sizes`. The same safety checks as
the known-game table apply (engine present in the build, `--auto-legacy`, saved
progress under another engine, per-game override). A missing or damaged lookup
file leaves detection unchanged.

## How a game is recognised

The fingerprint is SHA-256 over the text `RBKG1` plus a newline, the file size
(8 bytes, little endian) and the `.pak`'s directory table (the name, offset and
size of every file in it). Only the header and the directory are read, so it is
quick even for a pak of several GB. A directory larger than 32 MiB is refused.

**Limit:** two paks with the same size and the same directory table but
different file contents get the same fingerprint. Editing a file inside a pak
without changing its length does exactly that. Such an edited copy is treated
as the tested game. The table generator drops a fingerprint when tested paks
share it but disagree about the engine; it cannot know about paks it has never
seen.

## Saves

Settings, high scores, saved games and save states belong to one engine
(`OpenBOR/<engine build>/`; a build and its WebM variant share the folder, but
their save states do not load in each other).

So that the table never hides progress: if the tested engine's folder has no
progress for this game and another engine's folder does (`<pak>.sav`, `.hi`,
`.scr`, or a save state of a pak of the same size), the table is not used and
detection runs as before. The log says which engine holds the progress. To use
the tested engine anyway, choose it (`--engine`, `<game>.pak.ini`, the libretro
option).

Not covered:

* per-game settings (`<pak>.cfg`), which every launch writes, and
  `default.cfg`;
* save states that a libretro frontend keeps itself (RetroArch): they are bound
  to the engine that made them.

## `known_games.txt`

Optional. It adds or overrides entries without a rebuild.

* Standalone program: next to the program (`romsetbor.exe`).
* libretro core: in the frontend's save folder for the core (the folder that
  contains `OpenBOR/`).

One game per line: fingerprint (64 hex digits), engine name (or `none` to
remove a built-in entry), then an optional title. `#` starts a comment line.
Save it as UTF-8 or ANSI, not UTF-16. Lines that are not understood are
ignored; the last line for a fingerprint wins.

    # fingerprint                                                     engine title
    0f3c...(64 hex digits)...9a 8025_webm Some Game

To get a pak's fingerprint:

    python tools\gen_known_games.py --fingerprint "D:\Games\Some Game.pak"

**An old `known_games.txt` overrides a newer built-in table.** Delete it after
updating if you only used it for testing. The log warns when a line names a
different engine than the built-in table.

## `--detect-build`

When the table would be used, the JSON has one extra member; everything else is
unchanged, and `recommended` is still detection's own answer:

    "known_game":{"engine":"4153","title":"Some Game","source":"built-in","available":true}

`available` is `false` when that engine is not in this build. The member says
what the table holds; an explicit engine, `--auto-legacy` or saved progress
under another engine can still decide otherwise when the game is played.

## Rebuilding the built-in table

`common/known_games_table.c` is generated (the copy without any games matches
nothing):

    python tools\gen_known_games.py <RomsetStudio.testresults.json> --paks <pak folder> --cache <cache file>

then rebuild RomsetBOR. A test record is used only when it shows a confirmed
real fight with the recorded engine (`confirmed_real_fight()` in the script:
`gameplay.real_fight` is true and nothing speaks against it). Records without
that are left out. `--allow-unconfirmed` includes them, for testing only.

`--realfight <folder>` checks the database against the gameplay runs
(`<folder>/sweep/results.json` and `<folder>/recheck/results.json`; fields
`pak`, `engine`, `gameplay.real_fight`, `gameplay.crash`, `long_run`,
`other_engine_runs`; matched by pak file name). An entry whose engine was never
seen in a real fight there is left out and listed as `VETOED`. It can only
remove entries.

Records are matched to files by the SHA-256 of the whole file. The pak folders
are only read. `--cache` remembers hashes by path, size and modification time,
so a second run is quick. A list in `known_games.txt` format is also written
(`known_games.generated.txt`). Neither output contains paths.
