# Save states, rewind and pak preparation

RomsetBOR 1.0 beta 4 adds 10 save-state slots, optional hold-to-rewind history,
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
| 8025_webm | yes | yes | main engine; do not save during active WebM movie playback |
| 6330 | yes | yes | full build extra with the 6391 port layer |
| other extra engines (4432-7530) | no | no | the F1/F5 message reports unavailable; gameplay is unchanged |

States are engine-specific and build/layout-specific. A state records:

* format magic and format version (`RBT1` / `RST1`, version 1);
* the engine id (for example `8025` or `4153`);
* the original pak's size and 64-bit FNV-1a hash;
* every engine writable range's address and size, the arena base, the
  coroutine stack range/pointer, and the heap length;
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
```

The standalone program disables ASLR for its main executable, so a state also
loads after closing and restarting `romsetbor.exe` (same build and same pak).
Loading in the same process always uses the same engine section addresses.
If a different build or relocated module is used, the address check rejects the
state rather than guessing which words are pointers.

## Save-state files and slots

Ten slots are available (`1`-`10`). Files are written in the active engine's
writable Saves directory, next to the engine's own settings/savedata:

```text
<save dir>/OpenBOR/<engine>/Saves/state_slot_01.rbst
...
<save dir>/OpenBOR/<engine>/Saves/state_slot_10.rbst
```

`<save dir>` is `--save-dir <dir>` (or the executable's directory by default).
Only the active engine's directory is used; for example engine 8025 uses
`OpenBOR/8025/Saves/`.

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
  (`0x2A000000000`, up to 1.5 GiB) with a custom boundary-tag allocator. Host
  and SDL allocations outside the engine coroutine keep using the normal libc
  heap. The libco coroutine stack lives at the start of the same fixed arena.
* The pointer-rich bytes are restored only when the engine ranges and arena
  match; OS-owned handles (engine log `FILE*` and pak/cache file descriptors)
  are preserved from the current process across the restore via a per-engine
  fix-up hook, so restored states work after a restart too.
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
