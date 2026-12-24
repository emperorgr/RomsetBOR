# Game info extraction (`--extract-info`, `--extract-info-all`)

RomsetBOR can read a game pak and its `_Data\<Game>` companion folder
**without launching an engine** and write one JSON file per game with
characters, `com` moves, text/OCR-derived move names, controls, description,
notes and image classifications. The same file powers the in-game **F1 →
Move list** page and macro labels.

The extractor is strictly read-only for game content: it never modifies a
`.pak`, executable, `_Data` folder or `user.json`.

## Output files and cache key

Output directory (the contract used by Romset Studio):

```
<data dir>\gameinfo\<cache_key>.info.json
<data dir>\gameinfo\<cache_key>.user.json   (read-only for RomsetBOR)
```

`<cache_key>` is the game's key in
`<data dir>\cache\RomsetStudio.openborcompat`
(the lowercase absolute Windows path of the `.pak`, for example
`<game library> game.pak`),
slugified with this exact rule:

1. lowercase ASCII `A`–`Z` (all other bytes unchanged);
2. every maximal run of characters outside ASCII `[a-z0-9]` becomes a single
   `-`;
3. leading/trailing `-` are removed.

Example:
`<game library> ball z  gold [demo][v.3.0 build 4086].pak`
  ? `games-openbor-dragon-ball-z-gold-demo-v-3-0-build-4086-pak`.

For `--extract-info <path>` the absolute path of `<path>` is used. If the
same game is passed with different casing the slug is identical; if a
relative path is used from another working directory, pass the absolute
path (or the library root via `--extract-info-all`) so the key matches
Romset Studio's cache key.

### `info.json` schema v1

```json
{
  "schema": 1,
  "game": "Game name (pak stem)",
  "pak_sha256": "64 lowercase hex chars",
  "generated": "2026-12-21T19:21:41Z",
  "description": "Short game description from readme/about text, or empty",
  "controls": [{"button": "A", "action": "Attack"}],
  "characters": [
    {
      "id": "axel",
      "name": "Axel",
      "model_path": "data/chars/axel/axel.txt",
      "moves": [
        {
          "id": "freespecial3",
          "name": "Grand Upper",
          "auto_label": "Special 3 (→→A)",
          "input": "F F A",
          "input_display": "→→A",
          "source": "txt+pak",
          "source_file": "_Data/Game/moves.txt",
          "confidence": 0.95,
          "needs_check": false
        }
      ]
    }
  ],
  "images": [{"file": "_Data/Game/moves.png", "kind": "movelist"}],
  "notes": [{"file": "_Data/Game/readme.txt", "lang": "en", "excerpt": "..."}]
}
```

Field notes:

- `schema` is always `1`. All strings are UTF-8; JSON is written without a
  BOM and `generated` is UTC ISO-8601 (`YYYY-MM-DDTHH:MM:SSZ`).
- `pak_sha256` is the SHA-256 of the `.pak` bytes (for an unpacked folder
  source it is the hash of `data/models.txt` or of the path when absent).
- `characters` contains every `type player` model referenced by `load` /
  `know` in `data/models.txt` (in `models.txt` order). `id` is the slug of
  the model alias from `models.txt`, `name` is the model file's `name` line
  (falling back to the alias), `model_path` is the lowercase pak path.
- Pak moves come from `com <tokens...> <freespecialN>` lines in the model
  files. `id` is the target animation (`freespecial3` etc.). If the same
  animation is bound to a second distinct command, the additional moves get
  `-2`, `-3` suffixes (`freespecial3-2`) so ids stay unique; identical
  duplicate command lines are collapsed.
- `input` is the canonical uppercase token sequence (`D F A`), with `+`
  preserved for simultaneous chords (`F+A2`). `input_display` uses arrow
  glyphs and concatenated buttons (`↓→A`, `→→A`). `auto_label` is generated
  from the animation id + display input (`Special 3 (→→A)`), or the move id
  when no input exists.
- `source` is one of:
  - `pak` — input sequence from the pak, no documented name (`name` is
    `null`, `confidence` 1.0, `needs_check` false);
  - `txt` / `image` — named move from a document/OCR that did not match a
    pak move (`id` = `doc:N`, `confidence` < 0.6, `needs_check` true);
  - `txt+pak` / `image+pak` — documented name matched to a pak move by
    character + normalised input sequence.
- `source_file` is the pak model path for `pak`, or the `_Data/...` path
  (text/OCR) that supplied or matched the name.
- `confidence` is 0.0–1.0. `needs_check` is true when `confidence < 0.6`,
  when a match was ambiguous (multiple pak moves share the input sequence),
  or when two documents disagree about the name.
- Unmatched documented moves with no character context are placed under a
  pseudo-character `{"id":"general","name":"General","model_path":""}` at
  the end of `characters` (so `characters` may have one more entry than the
  playable count).
- `images[].kind` is `movelist`, `cover` or `other`. `images` lists all
  JPG/PNG/GIF files in `_Data\<Game>` (recursively) plus pak images whose
  names are obviously move-list-like (`howto`, `movelist`, `command`,
  `tutorial_moves`, ...); obvious sprite/level/background paths are skipped.
- `notes[].file` is the `_Data/...` path, `lang` is a best-effort language
  code (`en`, `it`, `es`, `pt`, `fr`, `de`, `el`, `ja`, `ru`), `excerpt`
  is the first ~300 bytes of the decoded UTF-8 text.

### `user.json` (written only by Romset Studio)

`<cache_key>.user.json` in the same directory is read by RomsetBOR and
overrides `info.json` (precedence: **user.json > info.json > pak-only
fallback**). RomsetBOR never creates or modifies this file.

The parser accepts nested or flat layouts for moves and characters:

```json
{
  "schema": 1,
  "characters": {
    "axel": {
      "name": "Axel Stone",
      "moves": {
        "freespecial3": {"name": "Grand Upper", "input": "F F A"}
      }
    }
  },
  "moves": {
    "axel/freespecial3": {"name": "Grand Upper", "input": "F F A"}
  }
}
```

- `characters[char].name` overrides the character display name; `char` is
  matched case-insensitively against character `id`, `name` or model alias.
- `moves[char/moveid]` (key `"<char>/<moveid>"`) or the nested
  `moves[char][moveid]` form overrides `name` and/or `input`; `input` is
  normalised (`d,f,a` → `D F A`) and `input_display` is regenerated.
- An array form is also accepted: `{"moves":[{"character":"axel",
  "id":"freespecial3","name":"..."}]}` and
  `{"characters":[{"id":"axel","name":"..."}]}`.
- Only non-empty strings replace existing values; unknown characters/moves
  are ignored.

The in-game macros (`<game>.macros.json` / `--macros`) use the resolved
move label (user override, then info name, then `auto_label`) when a macro
entry has no explicit `name`, matched by character and input sequence.
Macro files can still provide an explicit `name` to override this.

## CLI

```sh
romsetbor.exe --extract-info "<pak or folder>" --out "<dir>" [--data-dir "<_Data\Game>"] [--force]
romsetbor.exe --extract-info-all --library "<OpenBor root>" --out "<dir>" [--force]
```

- `--extract-info` extracts one `.pak` or unpacked folder and writes
  `<cache_key>.info.json`; prints one JSON summary line. Exit code `0` on
  success, `1` on failure (the reason is printed to stderr).
- `--extract-info-all` scans the immediate `*.pak` files of
  `--library` (the `<game library root>` root in
  this setup, including root paks whose documents live in `_Data\<Game>`),
  writes one info file per pak, and prints one JSON progress line per game
  on stdout:

  ```json
  {"done":1,"total":524,"game":"Aliens Survival"}
  ```

  Diagnostics and per-game failures go to stderr. Exit code `0` when the
  batch completes (even if individual encrypted/unsupported containers
  failed; failures are recorded in the optional stats CSV and stderr).
- `--data-dir <dir>` overrides the automatically discovered
  `_Data\<Game>` / next-to-pak folder for a single extraction.
- `--force` ignores the cache and re-extracts.
- Optional `--stats-csv <file>` appends one CSV row per game (including
  failed rows) with columns: `game, cache_key, status, cached, characters,
  moves, named_total, named_txt, named_image, matched_pak, doc_unmatched,
  needs_check, images, movelist_images, ocr_images, ocr_frames,
  ocr_ok_frames, notes, seconds, reason`.
- In-game options: `--gameinfo-dir <dir>` (or `gameinfo_dir` in
  `romsetbor.ini`, or `ROMSETBOR_GAMEINFO_DIR` environment variable) select
  the info directory. Without it RomsetBOR tries
  `<exe>/../../gameinfo` (the installed `data\emulators\romsetbor` layout),
  `<exe>/../gameinfo`, `<exe>/gameinfo`, `<data dir>/gameinfo`,
  and `./gameinfo`.

### Cache

Each successful extraction also writes a small hidden metadata file
`<out>/.gameinfo_cache/<cache_key>.json` containing the pak SHA-256, pak
size/mtime, `_Data` mtime, OCR counters and `data_dirs` (a hash of the names
of the data folders used). On re-run:

- if pak size/mtime are unchanged, its cached SHA-256 is reused (the 71 GB
  library is not re-hashed);
- if the SHA-256 and the `_Data` mtime match the previous run and the
  `.info.json` exists, extraction is skipped and the cached file is
  returned (summary shows `"cached":true`);
- if the data folder was renamed (also only in upper/lower case) or
  `--data-dir` names a folder with another name, the game is extracted again;
- a metadata file from an older version has no `data_dirs`. The cached file is
  kept, and the field added, unless its `_Data/<folder>/` paths name a folder
  that is no longer used.

Changing any file in `_Data\<Game>` (or the pak bytes) also invalidates the
cache. The `info.json` files themselves are the cache contract: deleting
one forces re-extraction for that game.

## Extraction behaviour

### Pak characters and moves

`data/models.txt` is read from the `.pak` (or unpacked folder); every
`load`/`know` model file with `type player` becomes a character. `com`
lines are parsed by the shared token parser in `common/move_input.h` (the
same parser used by `common/fb_macros_impl.h` for macro sequences), which
understands engine input tokens `u d f b l r`, `a`/`a1`–`a4`, `j`, `s`/`k`,
`+` chords and `->` separators used by all supported engine dialects
(3711–8025). Encrypted/non-standard `SPAK` containers are reported as
failures (unsupported).

### Text documents

All `.txt`, `.nfo`, `.md`, `.ini`, extensionless text files (for example
`Briga de Rua v3.0\info`), and HTML/HTM, RTF, DOCX and PDF documents under
`_Data\<Game>` (recursively; `Logs/` and `.git/` skipped) plus matching loose
files directly inside `_Data` (for example `World Heroes Supreme Justice
Extra moves_list.txt`, `Mighty Final Fight Forever MOVELIST.pdf`,
`Resident Evil Survive v.3.0.0.pdf`) are read:

- Plain text is UTF-8 (with/without BOM), UTF-16 LE/BE (BOM), otherwise
  legacy bytes are tried as CP1252 / CP1253 / CP1251 and the best
  language/word-plausibility score wins (Greek and Cyrillic included).
- HTML/HTM, RTF, DOCX and PDF are converted by the portable, standard-library
  helper `tools/gameinfo_doc_helper.py`. HTML headings, table breaks,
  character `<h4>` headings and arrow `<img>` filenames (`arrow_up/down/
  left/right`) are preserved as text/direction tokens. RTF skips font/colour
  tables, pictures and field instructions; DOCX reads `word/document.xml`;
  PDF handles Flate streams, object streams, ToUnicode CMaps and text
  positioning, and OCRs scanned pages through the local Tesseract (DCT/JPEG
  or Flate page images; TSV column positions are preserved). Loose PDFs are
  accepted by the loose-file matcher as well.
- Helper lookup: `ROMSETBOR_DOC_HELPER` / `GAMEINFO_DOC_HELPER`, then
  `<exe>/tools/gameinfo_doc_helper.py`, `<exe>/gameinfo_doc_helper.py`,
  `<tools dir>/gameinfo_doc_helper.py`. Python is found
  from `ROMSETBOR_PYTHON` / `PYTHON` or `python.exe`/`python3.exe` on `PATH`;
  Tesseract/tessdata are passed from the extractor's own lookup. Each helper
  call has a per-file timeout (default 120 s, override with
  `ROMSETBOR_DOC_TIMEOUT` seconds). If a helper, Python runtime or Tesseract
  is missing, or conversion fails/times out, the file is skipped gracefully
  and the reason is recorded as a note (`"[skipped: reason]"`) and on stderr;
  extraction continues.
- Changelogs, version history, update/history/log files and credits/licence
  files are excluded from move parsing (they are still read for notes).
  Generated animation sheets (multiple `Freespecial N` / `Attack 1 ... on
  second hit` labels and icon-only inputs) are also not treated as move-name
  lists.

The extractor then detects:

- **Move lists** in many formats: `Name: D F A`, `Name d, f, A`,
  `QCF+A` / `236+A` / `↓→A` / `down forward punch`, `A2`, chords,
  multilingual direction/button words (English, Spanish, Italian,
  Portuguese, French, German, Greek, Japanese), character headings
  (`Ashton Yeinsburrough (Ash):` or `Name (Alias)`), reversed
  `input = NAME` forms, `INPUT - NAME` (`+ A - Shield Crash`, `D U + A2 -
  Call a random helper`), prose `Press Down,Forward,Punch` / `Press ... (Move
  Name)` / `Press ... to perform Move Name`, tab/column-separated sheets and
  HOWTO tables (input prefixes with trailing OCR noise are accepted only up
  to the first complete input), and named rows in move-list sections
  (`Special Attacks`, `Personal command list`, `SPECIAL MOVES`, movelist
  tables) as no-input documented names. Generic animation labels (`Attack
  N`, `Freespecial N`), control labels, stats and sentence fragments are
  rejected rather than invented; ambiguous/conflicting documented names stay
  as `doc:N` with `needs_check:true`. Name-to-pak matching compares a
  normalised key where `+` chords are split into steps, so `QCF+A` matches
  `com d f a` and `F+A2` matches `com F + a2`.
- **Controls** (`A: Attack`, `J para atacar`, `WASD: Dirección`,
  `Player | Key | Function` tables, etc.). If no control lines are found,
  the standard logical buttons `A/A2/A3/A4/J/S/START` are emitted.
- **Description** from readme/about/info/comment-like documents (first
  descriptive paragraph; update/changelog/control headings skipped).
- **Notes** from every document (UTF-8 excerpt + detected language), plus a
  `[skipped: reason]` note when a helper conversion was not possible.

### Images and OCR

- Every JPG/PNG/GIF in `_Data\<Game>` is listed. GIFs are decoded with an
  internal LZW decoder and **every frame is composited** (disposals,
  transparency, interlacing). OCR runs on every frame for GIFs up to 24
  frames, and on 12–24 evenly spaced representative frames (first and last
  always included) for longer animations so a 600–1300 frame animated howto
  does not stall the whole library; multi-page short move-list GIFs are
  therefore fully covered frame by frame.
- Multilingual move-list filename hints classify/OCR images: `movelist`,
  `move_list`, `moves_list`, `moveset`, `command`, `howto`/`how to`,
  `como se juega`, `como jugar`, `controles`, `movimientos`/`movimento(s)`/
  `movimenti`, `mosse`, `comandi`, `tutorial_moves`, `special_moves`.
  Examples: `Godzilla Ultraman Gamera 3.0\Movelist.JPG`, `guardians of the
  hood 2 ver 1.01\como se juega.GIF`, `COMO_SE_JUEGA.GIF`.
- Art/site/screenshot assets are skipped for OCR (still listed as `other`/
  `cover`): `images/chars`, `images/helpers`, `images/brand`, `css`,
  `ScreenShots`, arrow sprites (`arrow_*`), backgrounds (`bg*`), logos/
  banners/covers/posters and similar site assets. Cover-classified images do
  not contribute OCR moves.
- Non-movelist images contribute OCR moves only when the OCR text contains
  move-list cues and at least three moves were found.
- Preprocessing: RGBA composited on white, grayscale, auto-invert dark
  backgrounds, Otsu threshold and integer upscale (2–4×) for small/normal
  images; tall images (height > 4200 px, e.g. long movelist sheets such as
  Godzilla's `Movelist.JPG`) are tiled vertically with overlap using
  anti-aliased grayscale 2× bilinear upscaling instead, saved as 8-bit PNG.
  Tesseract is invoked hidden (`CREATE_NO_WINDOW`) with `--psm 3` (and
  `--psm 6` for tall-image tiles) and TSV output; word positions are
  reconstructed into lines, preserving horizontal column boundaries as tabs
  for two/multi-column move lists, with keyword-based splitting of columns
  that OCR merged into one line. The language set starts with `eng` and
  adds the game's detected document languages (`ita/spa/por/fra/deu/ell/jpn`
  when their `traineddata` files are installed). Tesseract is located from
  `TESSERACT_CMD` / `ROMSETBOR_TESSERACT`, `<exe>/tools/tesseract/`,
  `<tools dir>/tesseract/` (portable copy with all
  languages), `C:/Program Files/Tesseract-OCR/`, then `PATH`.
- Multi-line OCR move lists (`Move name – Available at Level N` followed
  by an input line) are associated; button words such as
  `slash button` / `button` map to `A`. Unicode arrows (`↓→←↑` and
  diagonals) and ASCII `->` `<-` in OCR text are normalised. Raster arrow
  icon recognition is limited by Tesseract itself (icons are often read as
  garbage or dropped), so OCR-derived names that cannot be matched are
  kept as low-confidence `doc:N` entries with `needs_check:true` rather than
  silently guessed.

### Matching and confidence

For each documented move:

1. character is matched against `id`, `name`, model alias and heading words
   (including parentheses aliases; Levenshtein fallback for OCR typos);
2. the normalised input key is compared with every pak move of that
   character;
3. exactly one match updates the pak move (`name`, `source=txt+pak` or
   `image+pak`, `source_file`, `confidence` 0.95 text / 0.75 image, reduced
   for fuzzy character matches, inferred characters or low OCR quality);
4. multiple pak moves with the same input are ambiguous: candidates get
   `needs_check:true` and the documented move stays as `doc:N` with
   `needs_check:true`;
5. if a pak move already has a different documented name, both candidates
   are flagged `needs_check:true` and the extra documented name is kept as
   `doc:N` with `needs_check:true` (never silently dropped);
6. no match becomes `doc:N` under the matched character (or `general`)
   with `confidence` 0.20–0.59 and `needs_check:true`.

## In-game F1 Move list page

In the standalone player pressing **F1** pauses the game and opens the
options overlay. Select **Move list** (Enter) for the scrollable page:

- `Up`/`Down`/`PageUp`/`PageDown`/`Home`/`End` scroll;
- `Left`/`Right` switch characters (or the current player fallback when
  no info file exists);
- `Esc`/`Backspace`/`Enter` return to the options page, `F1` resumes;
- the page shows each character and its moves with name (user.json >
  info.json), ASCII input sequence, source and a `?` marker for
  `needs_check`;
- with no `info.json` for the loaded pak the page falls back to the
  engine's pak-only move list (`com`/`freespecial` definitions read by the
  per-engine getter), also scrollable.

The libretro core has no host-drawn in-game menu; the shared info reader is
still linked for macro labels and future frontends.

## Honest limitations

- `SPAK` encrypted paks (two titles in the local library) cannot be read;
  they are recorded as failures with reason
  `unsupported SPAK/encrypted container`.
- OCR quality depends on the image: clean text move lists read well, tiny
  photo-collage sheets and coloured raster arrow icons are unreliable.
  OCR results that are not confidently matched are never forced onto a pak
  move: they remain `doc:N` with `needs_check:true`. Long animated GIFs are
  OCR-sampled (all frames decoded, 12–24 representative frames OCR'd).
- Document move lists without a recognisable character heading or input
  sequence are not guessed; their source files still appear in `notes`.
- `_Data` folder matching is exact: case-insensitive exact folder name, or
  exact after normalising version spellings (`V0.67` = `Ver. 0.67`, `[v 3 0
  build 3780]` = `[V.3.0 Build 3780]`). Fuzzy prefix matching is deliberately
  not used: a folder never attaches to a different game or version (ambiguous
  or non-matching folders stay unlinked and are reported). Loose `_Data`
  files still match by a long normalised prefix with the game name (this is
  how the loose PDFs and `World Heroes ... moves_list.txt` attach).
- PDF/HTML/RTF/DOCX conversion depends on the portable Python helper and
  (for scanned PDF pages) Tesseract; when unavailable the affected documents
  are skipped with a recorded reason rather than failing the whole game.

## Fixtures and examples

`docs/gameinfo-examples/` contains three sample `info.json` files from the
real extraction plus one `user.json` override fixture:

- `sample1-dungeon-magic.info.json` — `_Data` text move list matched to pak
  moves (`txt+pak`), default controls, one pak howto image, note.
- `sample2-dnd-endless-quest.info.json` — OCR-derived move names from
  `_Data` JPG move-set images (`image`/`doc:N` with `needs_check:true`),
  image classification `cover`/`movelist`/`other`.
- `sample3-arcaders.info.json` — Unicode game name (`´`), CP1252 Spanish
  description/notes and controls, cover/banner images.
- `sample4-dungeon-magic.user.json` — example Romset Studio override for
  `sample1` (character name plus `moves[char][moveid]` and
  `moves["char/moveid"]` name/input overrides; read-only for RomsetBOR).

Hand corrections are lost when a file is rebuilt; see [reviewed-names.md](reviewed-names.md).
