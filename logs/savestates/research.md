# AnyBOR research notes (RomsetBOR save states + pak repair)

Date: 2026-12-19
Branch: `public-main`
Source studied: `D:\Downloads\AnyBOR-libretro` (clone of
<https://github.com/retrodiv/AnyBOR-libretro>, work folder outside the repo).

Licence boundary: only files carrying AnyBOR's own BSD-3-Clause header
(`SPDX-License-Identifier: BSD-3-Clause`, `Copyright (c) 2026 retrodiv
<retrodiv@proton.me>`) were used as design/reference. No code or data was taken
from `src/engines/3400` (that engine is separately licensed/non-commercial).
OpenBOR's own BSD-3-Clause engine sources already present in `engines/` were
modified/extended only for RomsetBOR's port layer and handle fixups.

## (a) Save states and rewind

Files read: `src/port/libretro/anybor_state.c` (BSD-3-Clause),
`anybor_state_layout.h`, `anybor_state_stream.h`, `anybor_state_config.h`,
`src/port/libretro/anybor_alloc.c` (BSD-3-Clause), `anybor_rewind.h`,
`src/glue/anybor_abi.h`, `src/glue/libretro.cpp`, `docs/ANYBOR.md`
("Save states and rewind").

### Captured state

* **Writable engine/module state**: snapshotting scans the module image's
  writable PT_LOAD segments (ELF/Mach-O) or writable PE sections
  (`IMAGE_SCN_MEM_WRITE`), excluding `.idata`, `.tls`, `.CRT` so loader-rebound
  imports are not restored. Inactive engines' linker-delimited BSS regions are
  excluded through `obor_engine_region` ranges supplied by the per-engine linker
  layout (`obor_state_set_regions`); the shared glue/runtime and active engine
  segments remain. GNU_RELRO segments are excluded on Linux. A 32-byte
  `build_identity` (profile/build/features/key hash) is stored and checked.
* **Allocator/heap**: the runtime links with
  `-Wl,--wrap=malloc/calloc/realloc/free/strdup`; every engine/static-lib/libco
  allocation lands in one contiguous arena at a fixed virtual address
  (`OBOR_ARENA_BASE_VA` 0x2A000000000 on x86-64, max 1.5 GiB; arena starts
  with a guard page, then a 16 MiB libco/co_derive stack, then dlmalloc heap
  grown sbrk-style through `obor_morecore()`). Foreign libc pointers outside
  the arena are recognised by address and passed to the real functions.
  Snapshots keep complete live dlmalloc chunks plus allocator metadata (and
  omit unused bytes in free chunks, OHS2 sparse heap encoding); restore rebuilds
  the arena at the saved break. The fixed base makes pointers inside the heap
  stable across processes when the module image base also matches.
* **Live coroutine stack**: the coroutine stack is fixed in the arena via
  `co_derive`. A snapshot stores the first page (cothread handle with saved
  SP/IP/callee registers) plus the live slice from parked SP − 128 (x86-64 red
  zone) to stack top; up to a 4 MiB stack window (`OBOR_STATE_STACK_WINDOW`).
  Below-SP bytes are ABI-dead. Restores copy the live slice back and keep the
  current process/front-end libco context.
* **Handles not serialisable**: pak file descriptors are patched into
  `packfile.c` per era (`obor_packfile_fixup()` validates `fstat` identity and
  reopens stale descriptors); main/cache PAK descriptors and engine log
  `FILE*` are retained from the current session across module restore.
* **Engine/build/content checks**: `obs_header` records magic `OBS1`, format
  version (7 for raw, 8/9/10 for resource variants), `profile_build`,
  `physical_build` (engine `OBOR_ENGINE_BUILD`), `build_identity`, segment
  table, `image_lo/image_hi` (module address), `boot_id`, `arena_used`,
  stack offset/length and heap length. States from another engine/build/layout/
  profile or a displaced module image are rejected before modifying the world.
  The v3 blob layout is:
  `header | segment table | segment data | stack head page | sparse heap | stack slice`
  (later OBS versions add resource manifest/padding windows).
* **Peak heap sizing**: `serialize_size_impl()` computes a fixed capacity bound
  before the frontend allocates rewind buffers. It starts from current sparse
  heap size + segments + stack window, plus `cold_pack_reserve()` (PACK
  directory size − 8, capped at 128 MiB, discounted to 5/8) for cold/loading
  transitions, and a persisted per-game observed heap peak
  (`<save>/<profile>/Saves/.obor_peak_sparse_v2_<pak>.txt`) with 1/3 growth
  margin. `g_size_bound` is monotonic in a run; captures that exceed it fail
  cleanly (manual saves can re-query a larger size). Rewind is a frontend ring
  over complete states; AnyBOR recommends 10 rewind frames / 256 MiB.
* **Rewind interface**: optional `retro_anybor_rewind_interface` v1 supplies
  `begin/capture/end` with two caller-owned non-overlapping complete state
  buffers; capture returns dirty ranges for incremental copies (write-watch /
  page tracking on Windows/Linux/macOS). Frame compression uses OBC1 block
  coding plus a resource manifest (Smart mode rebuilds source-backed resources
  exactly; Full keeps all bytes). No history is stored inside the core.

### What RomsetBOR reused/implemented

RomsetBOR's engines are partial-linked into one executable, so there is no
separate module per engine. We used the same ideas with our own implementation:

* per-engine `.data`/`.bss` sections are renamed (`obdata_<id>`,
  `obbss_<id>`) and their linker `__start/__stop` symbols give exact writable
  engine ranges (`common/fb_engine_glue.h`);
* wrapped allocations only while the engine coroutine is executing go into our
  own fixed-VA boundary-tag arena (0x2A000000000, 1.5 GiB max, 17 MiB stack
  reserve, custom allocator in `common/fb_savestate.c`); host/SDL allocations
  stay on the normal heap when the engine is suspended;
* snapshots store engine regions + stack head/live slice + complete heap, in a
  new RomsetBOR `RST1`/`RBT1` format with header engine id, pak FNV-1a 64 hash
  and size, format version, range/stack/arena validation, CRC32 and zlib
  compression; 10 disk slots live in the engine's writable Saves directory;
* OS handles are preserved/fixed up across restore (`openborLog`/`scriptLog`,
  `pakfd`/filecache `real_pakfd`) via per-engine hooks;
* rewind keeps up to 12 in-memory snapshots (captured every 15 frames) with
  shared 4 KiB heap pages and a 192 MiB page cap, off by default.

## (b) Damaged PACK repair and configured transforms

Files read: `src/glue/anybor_pak_repair.h` (BSD-3-Clause),
`anybor_pak_validate.h` (BSD-3-Clause), `anybor_pak_volumes.h`,
`anybor_transform.h`, `anybor_transform_vm.h/.c`,
`anybor_transform_source.c`, `examples/input_transforms.ini`,
`docs/CONTENT_TRANSFORMS.md`.

### Repair rule

* `obor_pak_header_repair_detect()` only considers a file whose magic is not
  `PACK`/`SPAK`, has version zero in bytes 4-7 and size 12..INT_MAX.
  It reads the trailing directory offset, walks every directory entry from
  that offset to EOF−4: entry header 12 bytes, name length 14..268, NUL
  terminated, printable/ASCII-case-folded names, `start` equal to running
  cursor starting at 8, data size within the data area, contiguous coverage
  ending exactly at the directory offset, at most 1,048,576 entries, and at
  least 2 entries and 2 anchor image records (`.gif` with `GIF87a`/`GIF89a` or
  `.png` with `\x89PNG\r\n\x1a\n` at their declared data positions).
  It never checks game names/hashes.
* `obor_pak_repair_header()` re-checks detection on the open input, writes
  `PACK` for bytes 0-3 and streams the remaining bytes to the prepared output.
* `obor_pak_repair_bias()` additionally detects a uniform stale base added to
  every directory `filestart` (complete tightly packed data area, every range
  meets the next with no gaps/overlap/reordering, combined size fills
  `[8, directory)`, two distinct GIF/PNG anchors confirm physical positions);
  it writes a corrected table while copying the data.
* `obor_pak_validate()` requires `PACK` (or redirected volumes format
  `0x00010100`), version zero, trailing directory in bounds, valid names and
  every asset range inside the data area; it specifically reports unsupported
  `SPAK` archives and corrupt/out-of-range assets before engine boot.

### Configured transforms

* AnyBOR's `AnyBOR.ini` lives only in the frontend system directory; it has
  `[transforms]` entries of the form
  `name = buffer func() { ... }`; the key `input` is selected (others are
  validated). `.anybor` descriptors can also carry a local `transform`
  function. Absent file = no transform; an existing malformed file rejects
  packed loading.
* The buffer language is a bounded byte-buffer VM with `uint64_t` variables,
  `if/else`, loops, `break/continue`, `reject()`, `return slice(offset,len)`,
  `read8/32/64`, `write8/32/64` (little-endian), `slice`, `scratch_slice`, and
  `parameters("...")`. `input` is read-only; `work` is copy-on-write; `scratch`
  is 64 KiB zeroed. Limits: 512 KiB config, 16 functions, 64 KiB source per
  function, 12 KiB compiled instructions, 4 KiB parameters, 1.5 GiB in-memory
  input (larger streamed with 64 KiB cache), instruction budget
  `1,000,000 + 128 * input_size` capped. No filesystem/network/external
  compiler.
* Ready examples in `examples/input_transforms.ini`:
  * `header_payload`: first LE u32 is total header size (>=4, <= input_size),
    returns `slice(start, input_size-start)`; rejects short/invalid header.
  * `range_payload`: two LE u32 values give absolute offset and length
    (`start >= 8`, length nonzero, bounds checked) and return that slice.
  * `little_endian_words`: reverses every complete 4-byte word (partial final
    1-3 bytes unchanged).
  * `copy_payload`: identity pass-through.
* Prepared results are validated as PACK before boot and published atomically
  in the save directory's `AnyBOR-cache/input-<8hex>/<name>.pak` with recipe
  identity; unchanged output keeps the original path and still gets structural
  checks.

### What RomsetBOR implemented

`common/pak_prepare.c` executes the same structural repair rule (with two
real-world compatibility refinements: archive names may be padded with extra NUL
bytes after the terminator, as many OpenBOR paks have; and the known Streets of
Rage X magic `1D 11 14 7F` is accepted by the bundled engines and is not
treated as damaged) and implements the
requested header / byte-range / 4-byte word-swap transforms with a compact
per-game INI `<game.pak>.ini` (no external VM/compiler). The input file is
never written; a changed image is validated and materialised as a private
cached copy under `<save>/OpenBOR/pakcache/<image-hash>/<basename>` for the
engine. Repair runs after transformation when the magic is damaged and the
directory structurally validates.

## (c) Engine auto-detection hints: AnyBOR vs RomsetBOR

AnyBOR evidence sources (`docs/AUTO_SELECTION_RULES.md`,
`docs/CONTENT_CONFIGURATION.md`, `src/glue/anybor_engine_identity.h`,
`anybor_content_config.h`, `anybor_content_scan.h`,
`anybor_engine_executables.h`):

1. Manual core option is authoritative.
2. External `AnyBOR.ini` `[imohash:zip:<digest>.overrides]` / `[imohash:pak:<digest>]`
   engine rules (sampled imohash identity, no bundled game hash table).
3. External/inner `.anybor` descriptor `[overrides] engine = <profile>`
   (explicit engine setting; variant suffixes retained).
4. Verified adjacent engine-executable identities: scans the content's own
   directory (not parent/siblings for a loose PAK; for unpacked content the
   directory containing `data/`), accepts binary names (`.exe`, `.appimage`,
   `.apk`, `.elf`, `.gpe`, `.dge`, `.opk`, `boot.dol`, `eboot.pbp`,
   `1st_read.bin`, bare `openbor*`), limits to 16 files / 64 MiB each / 128 MiB
   total / 1024 entries, hashes SHA-256 and looks up a generated catalog
   (`ENGINE_EXECUTABLES.json`, ~thousands of known OpenBOR builds/variants);
   conflicting hashes mark the identity ambiguous and are ignored.
5. Exact/imprecise `Build <NNNN>` filename tags (exact profile wins; interval
   tags intersect with compatible content bounds; dev-only variants are
   excluded from imprecise inference).
6. Content evidence: script/model/level syntax probes and versioned builtin/
   constant/property tables (palette `8bit`/`16bit`, removed/changed commands,
   bound scripts, dependency probe bounds) choose the newest compatible
   automatic profile when evidence narrows the candidate set.

RomsetBOR before this change had: `OpenBorLog.txt` build string, a single
nearby `.exe` scanned for ASCII `Build NNNN`, file/folder name build tags, and
full per-engine command/constant/property/script vocabulary scoring plus
WebM/FAB detection (`common/detect.c`, `detect_tables.h`).

Useful, low-risk additions made in `common/detect.c`:

* inspect **all** adjacent executable candidates within AnyBOR-style bounds
  (16 files, 64 MiB/file, 128 MiB total), sorted deterministically; conflicting
  builds are ignored as ambiguous instead of guessing the largest `.exe`;
* parse `Build NNNN` from **UTF-16LE** as well as ASCII executable strings
  (Windows PE version resources are commonly UTF-16LE);
* read explicit per-game hints from RomsetBOR's `<game.pak>.ini`
  (`engine=`/`build=`) and AnyBOR-style sibling `<stem>.anybor`
  `[overrides] engine=`, ranked above log/exe/name hints and below manual
  engine selection;
* retain existing log/name/content/FAB/WebM/auto-legacy behaviour unchanged.

Not copied: AnyBOR's large verified executable SHA-256 catalog and full
imohash/profile-rule database (they are content-identity data tied to
AnyBOR's 360-profile set and not needed for our vocabulary-based detector;
build-text parsing covers the same adjacent-exe evidence without a game
identity database). The research did confirm the value of the bounded,
multi-file, conflict-aware executable scan and explicit override hints, which
were added.
