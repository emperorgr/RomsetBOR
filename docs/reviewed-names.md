# Reviewed move names

`--extract-info` rebuilds a game's `<key>.info.json` from the game, so hand
corrections made to that file are lost at the next rebuild. A rebuild happens
when:

- `--force` is given;
- the file, or its entry in `.gameinfo_cache`, is missing;
- the .pak content changed (for a folder game: `data/models.txt`);
- a file in the game's data folders (`_Data/...`, `--data-dir`) changed.

Reviewed names are therefore kept apart, and applied after every build.

## Where they come from

1. The built-in table, `standalone/reviewed_names_table.c`, generated from
   `tools/reviewed_names.txt` by `python tools/gen_reviewed_names.py`.
2. An optional `reviewed_names.txt`, applied after the built-in table. On
   Windows it is read from the program's folder; on Linux and macOS from the
   current folder (the same rule as `known_games.txt`).

A game is recognised by the `pak_sha256` value in its info file. When lines are
added or changed, the next run applies them to the existing file without reading
the game again. Removing a line takes effect at the next rebuild (`--force`).

## Format

UTF-8, one rule per line, fields separated by tabs; `#` starts a comment line.
A `G` line starts a game.

    G  pak_sha256  title
    D  character  name  input  move_id
    S  character  name  input  move_id  to_character  to_name  to_model  new_name  new_input  source  source_file  confidence
    A  to_character  to_name  to_model  new_name  new_input  source  source_file  confidence  move_id

`D` deletes an entry, `S` confirms or corrects one (it is no longer marked
`needs_check`), `A` adds one. `character` is the character's `id`; `id#1` is the
second character with the same id. `input` is written like `D F A` and may be
empty, as may `move_id` and `to_model`. An entry is found by character, name and
input. If a new read no longer produces the old entry of an `S` line, the
corrected entry is added. Lines that are malformed or too long are ignored.

Test: `python3 test/test_reviewed_names.py <romsetbor program>`.
