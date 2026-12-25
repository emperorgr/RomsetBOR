# Save states, rewind and pak preparation

RomsetBOR 1.0 beta 6 adds 10 per-game save-state slots, save states on every build, during WebM videos and in the libretro cores, optional hold-to-rewind history,
in-memory PACK signature repair and simple per-game pak transforms. All state
files and derived pak copies are written under the writable RomsetBOR save
directory; the loaded game pak is never modified.

The design follows the ideas of AnyBOR (retrodiv, BSD-3-Clause); see
`CREDITS.md`.

## Supported engines

| Engine | Save/load | Rewind | Notes |
|---|---|---|---|
| 3711 | yes | yes | main engine |
| 4153 | yes | yes | main engine |
| 6391 | yes | yes | main engine |
| 7555 | yes | yes | main engine |
| 7735 | yes | yes | main engine |
| 8025 | yes | yes | main engine |
| 8025_webm | yes | yes | main engine; save/load works during WebM video (video resumes from the nearest earlier key frame); rewind history is not recorded while a looping video plays |
| 6330 | yes | yes | full build extra with the 6391 port layer |
| other 35 extra engines (4432-7530) | yes | yes | full build; see the limits below |

The 35 are: 4432, 4453, 4456, 4574, 4580, 4583, 4596, 4624, 4626, 4642, 4665, 4682, 4696, 4742, 4750, 4905, 5134, 6119, 6175, 6187, 6196, 6212, 6223, 6238, 6258, 6271, 6276, 6291, 6297, 6315, 6325, 6384, 6385, 7142, 7530.
Together with the eight above this is every build in `romsetbor_full.exe`. They
were tested on real Windows with the real game Bleach (`data/levels/1.txt`):
save, load in the same process, load after a restart and 300 more frames match
the saved continuation, and rewind exits cleanly (35/35). Other real games were
not tried on these engines. Their state hash reports 0 entities because the
extra engines do not expose the main-build `get_state` hook. Trophies,
cheats and other extras of the main builds are not added.

### Limits

* Same build only: a state from another build (for example after an update) is
  refused. In-game saves and high scores are not affected.
* Arena size: the 64-bit standalone programs (`romsetbor.exe`,
  `romsetbor_full.exe`) reserve up to 4 GiB for the engine arena/heap so large
  games (for example Final Fight LNS Ultimate v0.4, about 2.2 GiB heap) load.
  Libretro cores (library builds) and 32-bit targets keep the 1.5 GiB limit.
  The Windows x64 standalone build keeps the arena base, metadata and engine
  code/data addresses of the earlier 1.5 GiB build (it links the same engine
  objects at the same addresses), so save states made with that build still
  load in the new standalone program. Other platforms keep their normal
  same-build rule.
* Size limits are checked before allocating or writing: a slot state's raw
  image may be at most 3 GiB (zlib's `crc32`/`uncompress` length is a 32-bit
  `uInt`/`uLong`), and the compressed file may be at most 4 GiB - 1. The file
  size is read with 64-bit seek/tell functions on Windows and POSIX, so a
  compressed state over 2 GiB is not truncated. Libretro in-memory states keep
  the 1.5 GiB arena and the 2 GiB (`0x7fffffff`) zlib output cap; larger
  requests or oversized states fail with a message instead of truncating.
* Standalone `.pak` slots are keyed by pak content (size and directory table),
  so a renamed or moved `.pak` keeps its slots. Unpacked folder games and ZIP
  games are keyed by their path instead: a moved folder starts with empty
  slots (a renamed or moved ZIP is offered its old state). Changing
  `--save-dir` uses that save folder's own slots.
* RetroArch/libretro states are tied to the same core build, engine, game full
  path and save folder; moving or renaming the game or save folder makes the
  core refuse the state.
* Standalone save states work on Windows x64 and Linux x86_64.
* Libretro/RetroArch save states work on Windows x64 and Linux x86_64 only; on
  macOS, ARM and Android the cores report no save states.
* RetroArch: no rewind, run-ahead or netplay (and no frontend cheats).
* `8025_webm` rewind history is not recorded while a looping video plays.

States are engine-specific and build/layout-specific. A state records:

* format magic and format version (`RBT1` / `RST1`, version 2);
* the engine id (for example `8025` or `4153`);
* the original pak's size and 64-bit FNV-1a hash;
* every engine writable range's address and size, the arena base, the
  coroutine stack range/pointer, and the heap length;
* the host virtual frame clock, so the engine's frame/timer state resumes
  without a one-frame interval clamp (version 2; version 1 states are refused
  as an unsupported format);
* the engine's `.data` and `.bss` bytes, the live coroutine stack slice and the
  complete engine heap (zlib-compressed, with CRC32 checks on the compressed and
  uncompressed data).

Loading validates the format version, engine id, pak hash/size, engine range
addresses/sizes, stack/arena layout and heap block headers before touching the
live game. A mismatch is refused without changing the running game and is shown
on screen (and logged to stderr / `OpenBOR.txt` diagnostics), for example:

```text
Load state 1 refused: Save state is for engine 4153, current engine is 8025
Load state 1 refused: Save state belongs to a different pak file
Load state 1 refused: Save state was saved by a different build or address (module address differs)

Save states (F5/F7) from this version will not load after updating. In-game saves and high scores are kept.
RetroArch core only: Save state cannot be used: the game or the save folder has been moved or renamed
```

The standalone program disables ASLR for its main executable, so a state also
loads after closing and restarting `romsetbor.exe` (same build and same pak).
Loading in the same process always uses the same engine section addresses.
If a different build or relocated module is used, the address check rejects the
state rather than guessing which words are pointers.

If the engine chosen for a game has no save states and another suitable engine
has, the standalone program asks before loading. In the current build all 43
engines support save states, so this normally does not appear. See
[save-question.md](save-question.md). Each engine keeps its own saves.

## Save-state files and slots

Ten slots are available (`1`-`10`). Files are written in the active engine's
writable Saves directory, in a folder of their own for each game:

```text
<save dir>/OpenBOR/<engine>/Saves/states/<name>-<key>/state_slot_01.rbst
```

`<save dir>` is `--save-dir <dir>` (or the executable's directory by default).
`<name>` is the file name (up to 24 characters), there so that you can recognise
the folder. `<key>` is what identifies the game:

* a `.pak` is keyed by its size and directory table, so a renamed or moved pak
  keeps its slots and another version of the game gets its own. A pak that was
  patched without changing any size gets a second folder, ending `~<hash>`;
* a folder game, a ZIP or a pak without a standard directory is keyed by its
  full path. A renamed or moved ZIP is still offered its old state. A moved
  folder game starts with empty slots: its states hold the old file paths.

`8025_webm` shares the `8025` engine folder; its slot folders end in `_webm`.

A state is written to `state_slot_NN.rbst.tmp` first and then put in place, so a
save that fails leaves the previous one as it was.

### Slots from earlier releases

Earlier releases kept one set of slots per engine, shared by all games:
`Saves/state_slot_NN.rbst`. Loading an empty slot looks there for a state of this
game and copies it into the game's folder. The old files are never changed or
deleted, and another game's old file does not get in the way. As before, a state
loads only in the build that saved it, so after an update of RomsetBOR an old
state is copied but still refused.

### Keys

| Key | Action |
|---|---|
| `F5` | save the current game state to the active slot |
| `F6` | select the next slot (1 -> 10 -> 1) |
| `F7` | load the active slot |
| `F1` | pause and open the options/move-list menu |

The `F1` menu includes:

* `Save state (F5) slot N`
* `Load state (F7) slot N`
* `State slot: N (F6)` (Left/Right or Enter cycles)
* `Rewind: ON/OFF` (Enter/Left/Right toggles)
* the existing self-update entries when enabled

Use Up/Down to select, Enter to activate, F1 to resume. `1`-`4` still choose
the player shown in the move list. The active slot can also be chosen with
`--state-slot <1-10>` or `state_slot=N` in `romsetbor.ini`.

A successful save/load closes the late menu (load closes it so the restored
frame is shown) and displays a short notice. Loading snapshots the resumed
coroutine at the same yield point; the engine continues from the restored frame
with its random state, entities, scripts, audio state and framebuffers intact.

## Rewind

Engines without save states have no rewind either: holding the rewind key (or
turning `Rewind` on in the `F1` menu) says so and the game keeps running.

Rewind is **OFF by default** and has no overhead when off. Enable it with:

```text
--rewind
```

or `rewind=on` in `romsetbor.ini`, or toggle `Rewind` in the `F1` menu.

While enabled, the host captures a state every 15 frames (about 4 per second at
60 fps) into a bounded in-memory history of up to 12 snapshots (about 3 seconds).
The history shares unchanged 4 KiB heap pages between snapshots and uses a
192 MiB page-pool cap. Hold the rewind key (default `Backspace`, change with
`--rewind-key <key>` or `rewind_key=...`) to step backwards through that history;
release it to resume play from the restored point. The notice shows `REWIND`
and the current history depth. Rewind uses the same validation/restoration path
as slots but does not touch disk.

## Reusable state implementation notes

* Engine builds are partially linked into one object per engine. The per-engine
  `.data` and `.bss` sections are renamed (`obdata_<id>` / `obbss_<id>`) so the
  host gets exact writable range boundaries via linker start/stop symbols.
* Engine allocations (and libpng/libvorbis/zlib/libvpx allocations made while
  the engine coroutine is running) are served from a fixed virtual-address arena
  (`0x2A000000000`, up to 4 GiB in 64-bit standalone builds and 1.5 GiB in
  libretro library builds/32-bit builds) with a custom boundary-tag allocator.
  Host and SDL allocations outside the engine coroutine keep using the normal
  libc heap. The libco coroutine stack lives at the start of the same fixed
  arena.
* The pointer-rich bytes are restored only when the engine ranges and arena
  match; OS-owned handles (engine log `FILE*`, pak/cache file descriptors and
  every open DIRECT packfile handle) are preserved/reopened from the current
  process across a restore via per-engine fix-up hooks, so restored states work
  after a restart too. DIRECT packfile handles record their file path and data
  offset; after a restore the saved handle table is reopened and seeked to
  `data_base + saved_read_position`, keeping music/Vorbis streams and script or
  pak file readers alive across processes without leaking the old descriptors.
* The host virtual frame clock is stored in version 2 states and restored with
  the engine snapshot. Without it, an engine restored in a new process saw a
  positive/negative virtual-time jump on its first frame; the timer interval
  clamp then skipped game ticks for one frame, so the first post-load frame
  hash differed from normal continuation even though load "succeeded".
* 3711/4153's two remaining libc `rand()` AI checks use an engine-local,
  snapshot-covered LCG with the same default-seed sequence as the Windows C
  runtime (`fb_engine_rand`, first value 41), so AI actions after a load do not
  depend on process-global C runtime random state and existing macro/gameplay
  outcomes are unchanged.
* 8025_webm while a WebM video plays: before a state is captured, loading or
  rewinding, every decoder thread is stopped and its file handles closed. Each
  video's source, playback position, volume and repeat setting are kept in the
  engine memory that the state already holds; the decoder is started again at
  that position by the next engine frame. Picture and sound therefore resume
  from the nearest earlier key frame, so a short jump or pause is possible. A
  missing video leaves the game running; a file without a seek index is read
  from the start and frames before the saved position are skipped. Rewind
  history is not recorded while a looping video plays (it is reset instead),
  and rewinding to a state from before a non-looping video replays that video.
* Extra engines without state hooks report "Save states are not supported for
  engine <id>" on screen rather than silently doing nothing.
* Engine sections and the standalone image are built without dynamic relocation
  (`--disable-dynamicbase`), which makes module addresses reproducible across
  process launches on Windows. On other platforms the same address check
  applies; same-session operation works, and cross-process loads are accepted
  when the loader maps the image at the same address.

## Pak signature repair and per-game transforms

Before detection and engine start, RomsetBOR prepares the selected pak in
memory. The original file on disk is never written to; if the prepared image
differs from the original, it is published as a private cache copy under the
writable save root:

```text
<save dir>/OpenBOR/pakcache/<16-hex-image-hash>/<original-basename>
```

### Automatic damaged-PACK repair

If the first four bytes are not `PACK` or `SPAK`, the image is repaired in
memory to `PACK` only when the rest of the file validates as an ordinary
version-0 PACK:

* the version field (bytes 4-7) is zero;
* the trailing table offset points inside the data area;
* every directory entry has a valid name (padded NUL bytes after the name are
  accepted), contiguous data starts at offset 8 with no gaps, overlaps or
  reordering, and the directory exactly covers the data area;
* the directory ends with the trailing table offset;
* at least two image records named `.gif`/`.png` have matching signatures
  (`GIF87a`/`GIF89a` or `\x89PNG\r\n\x1a\n`) at their declared positions.

The known Streets of Rage X magic (`1D 11 14 7F`, accepted by the bundled
engines) is not damage and is left as-is. Archive names padded with extra NUL
bytes after the terminator are accepted (a common OpenBOR packer detail).

This is the same structural rule AnyBOR uses for a damaged PACK signature: game
identity is never consulted. If validation fails, the pak is left untouched and
the engine reports its normal load error. The original corrupted file remains
corrupted (useful for keeping a read-only library untouched); the repaired copy
is used by the engine and the log/on-screen notice says:

```text
PACK magic repaired in memory (cached copy)
```

### Optional per-game ini: `<game.pak>.ini`

Place an optional UTF-8/ASCII INI next to the pak, with the exact pak filename
plus `.ini` (for example `MyGame.pak.ini`). Unknown keys and malformed values
reject the load with a clear message. Supported keys:

```ini
# Remove a custom wrapper header before the PACK (bytes skipped at the start)
header_size = 12

# Or select an absolute byte range inside a larger container: offset,length
# (header_size and byte_range are alternatives; byte_range is absolute in the
# original file and is applied instead of header_size)
byte_range = 15,29029768

# Reverse every complete 4-byte word (a trailing 1-3 byte tail is unchanged)
word_swap = on

# auto (default), on, or off
repair = auto

# Optional detection hint (same as the .anybor descriptor below)
engine = 8025
```

Aliases accepted: `header`/`skip`/`skip_bytes`; `range`/`slice`; `words`/
`swap_words`; `fix_magic`.

Order of operations:

1. `header_size` or `byte_range` selects the container payload (if present).
2. `word_swap=on` reverses complete 4-byte words of that payload.
3. Damaged-PACK repair runs (unless `repair=off`) and the result is validated as
   a PACK/SPAK directory before caching/passing it to the engine.
4. `engine=` / `build=` is also read by `--detect-build` and automatic engine
   selection as an explicit per-game hint (highest priority automatic hint,
   below manual `--engine`/core option).

A transform result that fails validation is rejected before engine boot.

### AnyBOR-style `.anybor` descriptor hint

A sibling `<stem>.anybor` file in a test or game folder is also read by engine
detection for an `[overrides] engine = <build or name>` value, matching
AnyBOR's external descriptor hint:

```ini
[anybor]
payload = MyGame.pak

[overrides]
engine = 8025
```

(The descriptor is a detection/engine hint here; it does not extract archives.
Use the per-game `.ini` above for header/range/word-swap transforms.)

### Detection hint additions

Compared with AnyBOR's detection notes, RomsetBOR's detector now additionally:

* scans all adjacent executable candidates (`.exe`, `.appimage`, `.elf`, `.apk`,
  `.gpe`, `.dge`, `.opk`, `boot.dol`, `eboot.pbp`, `1st_read.bin`, bare
  `openbor*` names), with bounded file count/size (16 files, 64 MiB each,
  128 MiB total), instead of guessing from only one/largest `.exe`;
* ignores conflicting builds across multiple adjacent executables as ambiguous
  (as AnyBOR does for ambiguous executable evidence);
* reads `Build NNNN` tags from both ASCII and UTF-16LE strings in executables
  (Windows PE version resources often use UTF-16LE);
* reads explicit per-game `engine=`/`build=` hints from `<game.pak>.ini` and
  `[overrides] engine=` from sibling `<stem>.anybor` descriptors, with priority
  above log/exe/file-name hints (manual engine choice still wins).

Existing hints (`OpenBorLog.txt`, ASCII build tags in executables and file/
folder names, content vocabulary analysis, FAB/WebM detection) are unchanged.

## libretro cores (RetroArch)

The libretro cores support RetroArch's **Save State** and **Load State** on
Windows x64 and Linux x86_64 only: all 7 engines of `romsetbor_libretro` and
all 43 of `romsetbor_full_libretro`. On other platforms (macOS, ARM, Android)
the core reports no save states (`savestate = "true"` in the shared `.info` is
ignored because the core returns a size of 0). On 8025_webm, saving and
loading during a WebM video work the same way as in the standalone program.

Put the core in RetroArch's `cores/` folder and the new `.info` file in
RetroArch's `info/` folder. With an old `.info`, RetroArch does not offer save
states.

**When a state loads (same build only).** Only with the same core file (same
build), the same engine, the same game file in the same place and the same
save folder. A state is tied to the game's full path and the save folder:
moving or renaming either makes the core refuse it. It loads after closing and
reopening RetroArch. After updating the core, older states are refused.
In-game saves and high scores are not affected. A state made by
`romsetbor.exe` (`.rbst`) cannot be loaded in RetroArch, or the reverse.

Anything else is refused with an on-screen message and the running game is left
as it was: another game or engine, another build, a truncated or damaged file,
or a file of the wrong size. The core is linked to load at a fixed address. If
the system moves it anyway (for example Windows "Force randomization for images"
switched on), states work only until the game is closed, and older ones are
refused.

**Not supported: rewind, run-ahead and netplay.** A state is a copy of the
engine's whole memory, far too large and slow to make every frame. The `.info`
files declare `savestate_features = "basic"`, so RetroArch turns rewind and
run-ahead off. If a frontend tries anyway, the core refuses with a message.

**Size and speed.** The size is fixed when a game is loaded: the memory in use at
that moment plus 64 MB, rounded up to 16 MB. The content is compressed inside
it, so the game can grow further as long as the compressed data fits; if it
does not, saving is refused with a message. With the small test game the size is
80 MB, a save takes about 50-150 ms and a load 20-120 ms, and the file RetroArch
writes (with its own compression on) is about 1 MB. A deliberately heavy test
game with 250 MB of pictures that cannot be compressed gave a 304 MB state,
1.9 s to save and 0.7-1 s to load.

These figures and tests come from small test games on Linux and under Wine.
Real Windows was later tested with the Windows test host (all 7 and all 43
engines), real games on the seven main engines including a 386 MB pak
(Streets Of Rage X V36, 848 MB state), and the synthetic WebM test mod. Real
Windows states match after a load, load after restart, refuse the same bad
inputs as above, and report the fixed core address (`core at 0x2b4000000000`
for the full core, no "(this session only)"). Real RetroArch was tested on
Linux x64 only; please report problems with other RetroArch setups. Put the
core in RetroArch's `cores/` folder and the `.info` file in `info/`.

## Not provided

**`.sav` version check.** Upstream OpenBOR's check of the version stored in a
`.sav` file never fires (`loadGameFile` compares the number of items read with
the size of one item), so a `.sav` written by a different layout is not
rejected. It is left as upstream has it. Each engine build keeps its own Saves
folder, which avoids mixing layouts.

## Heap and peak sizing note

RomsetBOR snapshots size themselves to the engine arena's live heap length
(the current allocator break) and allocate the snapshot/compression buffer for
that exact length; rewind history uses page-shared dynamic snapshots capped at
192 MiB. There is no fixed frontend state capacity to pre-size, so a learned
per-game heap peak would not reduce memory use or save-state size. Such a
per-game peak cache was deliberately not added: it would add a writable-dir
side file without a memory/size benefit, and trimming or skipping heap bytes
would change restore semantics for games that currently work. Existing save
states for `.pak` games keep the same pak identity; loose-folder and zip
content use a 64-bit content hash bound the same way.
