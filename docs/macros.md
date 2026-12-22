# Move macros (`<game>.macros.json`)

RomsetBOR can play a one-button special move for a character. A macro is a
small JSON file next to the game pak that maps a physical trigger (a gamepad
button/combo or, in the standalone player, a keyboard key) to a sequence of
OpenBOR inputs. On the trigger press the engine injects the sequence into that
player's normal input path for the next frames, so the game's own `com` /
`freespecial` recognition (`check_combo`) starts the move naturally.

The file is read-only: RomsetBOR and Romset Studio never write into the game
folder. Without a macro file nothing changes in normal play.

## Where the file is read from

| Source | Behaviour |
|---|---|
| `<game>.macros.json` next to the pak | Auto-loaded (read-only). For `Paks/MyGame.pak` the file is `Paks/MyGame.macros.json`; `Paks/MyGame.pak.macros.json` is also accepted as a fallback. |
| `--macros <file>` (standalone) / `macros=<file>` in `romsetbor.ini` | Overrides the auto-loaded file. Relative paths are resolved from the working directory. |
| Libretro core | Auto-load only (the core has no command line). Gamepad triggers work normally; see keyboard triggers below. |

A missing file means macros are off. A malformed file or a bad entry writes a
warning to `OpenBorLog.txt` and the bad entry is skipped; the game still runs.
The file is UTF-8 JSON (a UTF-8 BOM is accepted), up to 2 MB.

## File format

```json
{
  "macros": [
    {
      "name": "Dash punch",
      "trigger": "LB+X",
      "player": 1,
      "character": "Ryu",
      "sequence": ["D", "DF", "F", "A"]
    }
  ]
}
```

The top level may be an object with a `macros` array (alias `entries`), a bare
array of entries, or a single entry object.

### Entry fields

| Field | Required | Meaning |
|---|---|---|
| `trigger` | yes | Physical input that starts the macro: a string such as `"X"`, `"LB+X"`, `"key:z"`, or an array of strings `["LB", "X"]` (same as `LB+X`). Aliases: `button`, `combo`. |
| `player` | no (default `1`) | Player number `1`–`4`. Gamepad triggers are read from that player's port. Alias: `port`. |
| `character` | no | Model name (case-insensitive) from the game's model file, e.g. `"CaptainAmerica"` or `"ryu"`. Omit, use `""` or `"*"` for a global macro that applies to every character. Alias: `model`, `char`. |
| `sequence` | yes | Array (or whitespace/comma separated string) of steps, see below. Aliases: `steps`, `inputs`. |
| `name` | no | Optional label shown in `--macro-test` logs. When omitted, RomsetBOR looks up the move name from the game info (`user.json` > `info.json` > `auto_label` in `<gameinfo-dir>/<cache_key>.info.json`, see [gameinfo.md](gameinfo.md)) using the character and input sequence. |

### Trigger syntax

Buttons are physical **gamepad/SDL labels** (the same labels used by
`romsetbor_controls.ini` and Romset Studio's XInput layout):

| Trigger token | Physical button |
|---|---|
| `A`, `B`, `X`, `Y` | Face buttons (Xbox/SDL names: A south, B east, X west, Y north) |
| `LB`, `RB` (aliases `L1`, `R1`) | Shoulder buttons |
| `LT`, `RT` (aliases `L2`, `R2`) | Triggers |
| `L3`, `R3` (aliases `LS`, `RS`) | Stick clicks |
| `Back` / `Select`, `Start` / `Menu` | Menu buttons |
| `Up`, `Down`, `Left`, `Right` (also `DPadUp`, `DPUp`, …) | D-pad |

Join buttons with `+` to require a combination, e.g. `"LB+X"` or
`["Select", "Start"]`; all listed buttons must be held. Triggers are
edge-triggered: pressing while a macro is already playing is ignored, and a
button held through a menu does not fire on entering gameplay.

Optional prefixes `pad:`, `joy:`, `gc:` and `button:` are accepted. A `rp:`
(or `retropad:`) prefix addresses raw RetroPad names (`rp:a`, `rp:b`,
`rp:x`, `rp:y`, `rp:l`, `rp:r`, `rp:l2`, `rp:r2`, `rp:l3`, `rp:r3`,
`rp:select`, `rp:start`, `rp:up`, `rp:down`, `rp:left`, `rp:right`).

**Keyboard triggers** use `key:<SDL key name>` (Romset Studio can use the same
names as `romsetbor_controls.ini`, e.g. `key:a`, `key:z`, `key:return`,
`key:space`, `key:left shift`, `key:f1`). A bare single character or known key
name (`"z"`, `"f1"`, `"return"`) is also accepted. Keyboard triggers are read
from the physical keyboard by the standalone player. A libretro core normally
does not expose a keyboard to the core; use a gamepad trigger there (a
frontend key mapped to a RetroPad button can still be used as a gamepad
trigger).

### Sequence steps

Each step is either a string token or an object:

```json
"sequence": [
  "D",
  {"input": "F", "delay": 1, "hold": 2},
  "A"
]
```

| Step key | Meaning |
|---|---|
| `input` (aliases `token`, `keys`, `buttons`, `step`, `value`, `key`) | Token string. An object with no token is a neutral wait step (`-`). |
| `delay` (aliases `wait`, `gap`, `before`) | Number of neutral frames to wait **before** injecting this step (default `0`). |
| `hold` (aliases `frames`, `duration`) | Number of frames to hold this step's keys, including the injection frame (default `1`, clamped `1`–`4`). |

A sequence may also be a single string split on whitespace/commas, e.g.
`"D DF F A"`.

#### Tokens

| Category | Tokens |
|---|---|
| Directions | `U` up, `D` down, `F` forward, `B` backward, `UF`, `UB`, `DF`, `DB`; optional absolute `L` left, `R` right, `UL`, `UR`, `DL`, `DR` |
| Buttons | `A` / `A1` attack, `A2`, `A3`, `A4`, `J` jump, `S` or `SP` special, `ST` / `START` start |
| Combinations | join tokens with `+`, e.g. `"A+J"`, `"D+A"`, `"UF+A"` |
| Neutral | `-` (also `NONE`, `NEUTRAL`) |

Tokens are case-insensitive (`d`, `DF`, `a2` work).

**Forward/backward are relative to the character's facing on every injected
step.** When the character faces right, `F` injects physical right and `B`
injects physical left; when facing left, `F` injects physical left and `B`
injects physical right. The engine's own input refresh adds its
`FLAG_FORWARD` / `FLAG_BACKWARD` flags from the current facing, exactly as it
does for a human player, so a `com D F A` or `com F F J` move works in either
direction. `L`/`R` are absolute physical directions if a game really needs
them.

#### Timing and the combo window

- Default cadence is **one step per frame**. Delays and hold frames add time.
- While a macro is playing, that player's normal input is ignored; the
  trigger that started it is ignored; a new trigger press is ignored until the
  sequence finishes. Normal input resumes on the frame after the last step
  (or immediately if the player/mode becomes invalid).
- If two consecutive steps resolve to the same keys (e.g. `F` then `F`), one
  neutral release frame is inserted automatically between them so the engine
  sees a second press edge for `com F F ...` sequences.
- OpenBOR's command window is about `GAME_SPEED / 4` = 50 ticks (about
  0.25 s, 12–15 frames at 60 fps). Macros are validated against a 12-frame
  span: per-step delays are clamped to 0–8 frames, holds to 1–4 frames, and a
  sequence whose total span would exceed 12 frames is compressed to
  1 frame/step with a warning. Sequences longer than 12 steps are rejected as
  bad entries (OpenBOR's legacy `com` limit is 24 inputs, but a longer macro
  cannot fit the combo window).

## Safety and disabled states

- Triggers are read only from the physical input layer (latched RetroPad
  state and, in the standalone player, the SDL keyboard state). Game scripts
  cannot fire a macro, and macros never modify the game's files.
- Macros are inactive outside gameplay: no level or no live player entity,
  cutscenes (`currentScene`), title/select/options/game-over/hall-of-fame/
  completion/credits screens, and OpenBOR replay/recorded-movie playback
  (`A_REC_PLAY`). OpenBOR in this port has no netplay subsystem; the same
  non-interactive/replay guards keep macros off in attract/demo/recorded
  playback modes.
- A per-character macro is checked every frame against the player's current
  model (`ent->defaultmodel`, falling back to `ent->model`), case-insensitive.
  With another character the trigger is ignored and (under `--macro-test`) a
  `skip` line with `reason:"character_mismatch"` is logged.
- With no macro file (and no `--macros` path), the input hook returns
  immediately and normal play/cheats are unchanged.

## `--macro-test` logging

`--macro-test` (or `macro_test=on` in `romsetbor.ini`) writes
`ROMBOR_MACRO_JSON {...}` lines to `OpenBorLog.txt` and to stderr. Without the
flag, only configuration/warning lines for a macro file that is actually
present are written. Each line is one JSON object:

| `event` | Example fields |
|---|---|
| `config` | `engine`, `file`, `count`, `skipped`, `test` |
| `warning` | `engine`, `message` (bad JSON, invalid trigger/token/player, compressed timing) |
| `trigger` | `player`, `macro`, `name`, `character`, `model`, `trigger`, `steps`, `facing` |
| `skip` | `player`, `macro`, `reason` (`character_mismatch`), `expected`, `actual` |
| `inject` | `player`, `macro`, `step` (1-based), `token`, `facing` (`left`/`right`), `resolved` (physical keys, e.g. `D`, `L`, `R+A`), `phase` (`inject`, `delay`, `release`, `hold`), `keys`, `newkeys` |
| `special` | `player`, `macro`, `step`, `anim` / `anim_id`, `anim_name` (e.g. `freespecial4`), `recognized:true`, `source:"macro"`, `facing`, `since_inject` |
| `complete` | `player`, `macro` |
| `cancel` | `player`, `macro`, `reason` (`mode`, `no_entity`, `character`) |

`special` is emitted when the engine changes the player's animation to
`special`, `special2` or `freespecial`…`freespecial8` on the frame after an
injected press (or while the macro is active), which is the signal that
`check_combo` / `check_costmove` accepted the injected `com` sequence.

## Examples

Global macro (all characters), Xbox X trigger, D-F-A command (`com d f a`):

```json
{
  "macros": [
    {
      "name": "Dragon punch",
      "trigger": "X",
      "player": 1,
      "sequence": ["D", "F", "A"]
    }
  ]
}
```

Per-character macro with a shoulder + face combo trigger:

```json
{
  "macros": [
    {
      "name": "Ryu dash jump",
      "trigger": "LB+X",
      "player": 1,
      "character": "ryu",
      "sequence": ["F", "F", "J"]
    },
    {
      "name": "Fireball",
      "trigger": "key:x",
      "player": 1,
      "character": "ryu",
      "sequence": ["D", "F", "S"]
    }
  ]
}
```

Per-step delays and holds:

```json
{
  "macros": [
    {
      "trigger": "R3",
      "player": 1,
      "sequence": [
        "D",
        {"input": "DF", "hold": 1},
        {"input": "F", "delay": 1},
        {"input": "A", "delay": 1, "hold": 1}
      ]
    }
  ]
}
```

Neutral wait and a simultaneous button chord (`com` with two buttons in one
step where the game supports it):

```json
{
  "macros": [
    {"trigger": "LT", "sequence": ["-", "A+J"]}
  ]
}
```

### Notes for Romset Studio / macro file writers

- Read a model's `com` lines from the pak (for example
  `com d f A freespecial3`) and translate each `com` token to a sequence step:
  `d`→`D`, `u`→`U`, `f`→`F`, `b`→`B`, `a`/`a1`→`A`, `a2`→`A2`, `a3`→`A3`,
  `a4`→`A4`, `j`→`J`, `s`/`k`→`S` (or `SP`). Drop the final animation
  (`freespecialN`) from the sequence; it is the result, not an input.
- Use the model's `name` (case-insensitive) in `character`; use no
  `character` for a global macro.
- Prefer 3–6 steps and 0–2 frame delays so the macro stays inside the 50-tick
  combo window (`D`, `D`, `S` and `D`, `F`, `A` style commands fit in 3–4
  frames by default).
- Check `--macro-test` output on a test pak in a temp folder (never write into
  the game library); a `special` line with `recognized:true` confirms the
  engine accepted the move.
- Omit `name` (or leave it empty) to let RomsetBOR fill the label from the
  shared game-info `info.json` / `user.json` (`cache_key` = slugified path
  key; see `docs/gameinfo.md`). An explicit `name` always wins.
