# RomsetBOR options, `romsetbor.ini` and `romsetbor_controls.ini`

This document covers the standalone `romsetbor.exe` (`romsetbor_full.exe`) host
options, config file, controller handling, gameplay helpers and in-engine
translation. All settings are host-side; the bundled OpenBOR engines benefit
from them where the engine feature is supported.

Windows release builds link SDL2 statically, so the executables do not need
`SDL2.dll`. The Linux x64 and macOS (arm64/x64) BETA builds use the same host
options with system SDL2/OpenGL; self-update and its options are Windows-only.

## Command line

| Option | Meaning |
|---|---|
| `<game.pak\|folder\|zip>` | Game pak, unpacked folder (with `data/models.txt`, or the `data` folder itself) or single-game `.zip` to run. |
| `--engine <name>` | `auto` (default: file-name tag, then detection) or one of `--list-engines`. |
| `--list-engines` | Print the engine versions built into this executable, one per line (`auto` is not listed). |
| `--list-pads` | Print connected pads as JSON and exit (no window). |
| `--pad-test` | Open a small live input diagnostics window. Esc exits. |
| `--config <file>` | Load `romsetbor.ini`. Default: next to the executable, or `<save dir>/romsetbor.ini` when `--save-dir` is used. |
| `--controls <file>` | Controller mapping file. Default: `<save dir>/romsetbor_controls.ini`. |
| `--allow-cheats` | Ignore a mod's `nocheats` setting and expose the engine Cheats menu where supported. |
| `--cheat-lives` | Keep the player's lives at the highest value seen (main engines; a hold, not a raise). |
| `--cheat-credits` | Keep credits at the level-set maximum (main engines). |
| `--cheat-health` | Keep player health at the model maximum (main engines). |
| `--cheat-onehit` | Leave enemies at 1 HP so the first hit kills them (main engines). |
| `--unlock-secrets` | Make secret/hidden playable characters selectable, including `know` models (main engines). |
| `--start-as <character>` | Skip the select screen and start P1 as that model; `random` picks a seeded random selectable player; a missing model falls back to the normal select screen and is logged. |
| `--cheat-status <file>` | Append JSON `cheat_state` lines (lives, credits, health, enemies, one-hit kills) for tests and Romset Studio. |
| `--macros <file>` | Load a move-macro JSON file instead of `<game>.macros.json` (read-only; see [macros.md](macros.md)). |
| `--macro-test` | Log macro triggers, per-frame injected inputs and recognised specials as `ROMBOR_MACRO_JSON` lines. |
| `--list-characters <pak\|dir\|zip>` | Print playable characters as JSON and exit (no game launch). |
| `--skip-intro` | Skip the startup logo and the mod's intro scene(s). |
| `--auto-start` | Drive title, mode/character select and level-based custom menus with Start/movement/confirm input until gameplay starts; picks the first playable game mode. |
| `--fast-forward-key <key>` | Key for fast-forward (default `Tab`, SDL key name, `none` disables). |
| `--ff-speed <2-8>` | Fast-forward multiplier (default `4`). |
| `--ff-toggle` | Fast-forward is a toggle instead of hold. |
| `--quick-exit` | Enable quick exit: configured key or Select+Start held 2 s saves settings and closes, skipping quit/outro. |
| `--quick-exit-key <key>` | Quick-exit key (default `Esc`). |
| `--rewind` | Enable in-memory rewind history (default **OFF**; see [savestates.md](savestates.md)). |
| `--rewind-key <key>` | Hold to rewind while enabled (default `Backspace`, SDL key name). |
| `--state-slot <1-10>` | Active save-state slot for F5/F7 and the F1 menu (default `1`). |
| `--skip-outro` | Skip the quit/credits outro where the engine has one. |
| `--skip-endings` | Skip trailing ending cut scenes, final Hall of Fame and credits. Off by default. |
| `--check-updates-at-startup` | Windows-only: check release metadata once at startup (config key `check_updates_at_startup`, OFF by default). Only metadata is read; nothing is downloaded automatically. |
| `--check-updates` | Windows-only: check the latest release and print JSON metadata (no download). |
| `--install-update` | Windows-only: verify/download/stage an update for `romsetbor-updater.exe` and exit. |
| `--rollback-update` | Windows-only: restore the newest `backups\updates\<timestamp>` backup via the helper. |
| `--studio-launch` | Hide/disable self-update (also `ROMSET_STUDIO_LAUNCH=1`). |
| `--update-menu-dump` | Print the self-update menu state and exit (diagnostic). |
| `--save-check-at-startup on\|off` | Save the new option without changing other config lines (diagnostic). |
| `--translation <file>` | Load a UTF-8 `original=translation` table and translate displayed text. |
| `--dump-text <file>` | Record every distinct displayed string for building translations. |
| `--video-driver sdl\|gl\|auto` | Renderer. `auto` (default) prefers OpenGL when available. |
| `--shader <path.glslp>` | Load a specific libretro GLSL preset. |
| `--shader-preset <name>` | Load `shaders/<name>.glslp` next to the executable (or in `./shaders`). |
| `--shader-auto` | Choose a preset from the game width: `<=480` → `crt-easymode`, `>=640` → `sharp-bilinear`, otherwise `xbr-lv2`. |
| `--scale-mode integer\|fit\|stretch` | GL presentation scaling (default `fit`). |
| `--aspect original\|4:3\|16:9\|W:H` | GL output aspect (default `original`). |
| `--render-preview <in.png> <preset> <out.png> [W H]` | Run the preset offline on an image and save a PNG (no game launched). |
| `--capture-dir <dir>` | PNG screenshot/capture directory (default `<save dir>/captures`). |
| `--auto-capture <states>` | Auto-capture comma-separated `title,select,gameplay,gameover,stage`. |
| `--capture-play-seconds <n>` | Auto-play/capture time for gameplay (default 20). |
| `--capture-timeout <sec>` | Auto-capture timeout in seconds (default 90 overall, 30 game-over wait; when set, both use this value). |
| `--capture-force-gameover` | End the gameplay level as a game over once the gameplay candidate is collected (or gameplay capture time elapses), for `gameover.png` capture. |
| `--capture-exit` | Exit after auto-capture/auto-clip finishes. |
| `--capture-shader` | Capture post-shader output where available. |
| `--ffmpeg <path>` | ffmpeg executable for F9/auto-clip. |
| `--auto-clip <seconds>` | Automatically record a clip (title/attract). |
| `--auto-clip-gameplay` | Start the auto-clip after auto-play reaches gameplay. |
| `--record-shader` | Record post-shader output instead of native frames. |
| `--extract-assets <pak\|dir\|zip> <outdir>` | Export images + `assets.json` from a pak, unpacked game or single-game zip. |
| `--detect-build <pak\|dir\|zip>` | Analyse the mod against every engine's own command/script vocabulary and print JSON (no game launched). |
| `--detect-build-batch <dir> <out.json>` | Scan loose `.pak`, `.zip` files and game folders below a folder, one JSON report (read-only for games). |
| `--auto-legacy` | `--engine auto`: restore the old fewest-unknowns / oldest-on-a-tie rule (and main engines only). |
| `--fullscreen` | Start fullscreen. `F11` or `Alt+Enter` toggles. |
| `--scale <n>` | Window size is `n` times the game resolution (default `2`). |
| `--gamma <n>` | OpenBOR gamma, `-255` ... `255` (default `0`). |
| `--no-analog` | The left stick does not move like the D-pad. Per-player `analog_dpad` overrides it. |
| `--no-rumble` | Disable controller rumble. |
| `--save-dir <dir>` | Where `OpenBOR/` (settings, saves, logs) is written. Default: next to the executable. |
| `--licenses` | Print the embedded `LICENSES.txt` (RomsetBOR/OpenBOR/FartsBOR, AnyBOR BSD-3 and bundled dependency notices) and exit. |
| `-h`, `--help` | Usage. |

Command-line options override values from `romsetbor.ini`. `--list-*` and
`--pad-test` are run modes and are not config keys.

## `romsetbor.ini`

A flat `key=value` file; `#`/`;` start comments, `[section]` lines are ignored,
and hyphens or underscores are accepted in keys. Example:

```ini
engine=auto
allow_cheats=on
skip_intro=on
auto_start=on
fast_forward_key=Tab
ff_speed=4
ff_toggle=off
quick_exit=on
quick_exit_key=Esc
skip_outro=on
skip_endings=off
check_updates_at_startup=off
controls=romsetbor_controls.ini
translation=translation.ini
dump_text=displayed-text.txt
save_dir=.
```

Recognised keys: `engine`, `fullscreen`, `scale`, `gamma`, `analog`, `rumble`,
`save_dir`, `controls`, `allow_cheats`, `cheat_lives`, `cheat_credits`,
`cheat_health`, `cheat_onehit`, `unlock_secrets`, `start_as`, `cheat_status`,
`macros` (`macro_file`/`macros_file`), `macro_test`,
`skip_intro`, `auto_start`,
`fast_forward_key` (`ff_key`), `ff_speed`, `ff_toggle`, `quick_exit`,
`quick_exit_key`, `rewind`, `rewind_key`, `state_slot` (`savestate_slot`),
`skip_outro`, `skip_endings`, `check_updates_at_startup`
(`check_updates`), `translation` /
`translation_file`, `dump_text` / `dump_text_file`, `video_driver`, `shader`,
`shader_preset`, `shader_auto`, `scale_mode`, `aspect`, `capture_dir`,
`auto_capture`, `capture_play_seconds`, `capture_timeout`,
`capture_force_gameover`, `capture_exit`, `capture_shader`,
`ffmpeg`, `auto_clip`, `auto_clip_gameplay`, `record_shader`, `auto_legacy`,
`detect_build`, `detect_build_batch`, `detect_out`.

Booleans accept `1/0`, `on/off`, `yes/no`, `true/false`, `enabled/disabled`.

## Content types: `.pak`, unpacked folders and ZIP games

RomsetBOR accepts three content forms in the standalone executable and in the
libretro cores:

* **`.pak`** — the existing packed OpenBOR archive. Behaviour is unchanged
  (including `.pak.ini` transforms/repair and save-state pak identity).
* **Unpacked game folder** — a folder containing `data/models.txt`, or its
  `data` folder itself (RomsetBOR uses the parent as the game root). The
  engine is chosen normally from the content, `[ob<build>]` folder/file-name
  tags and adjacent executable build strings. The game folder is strictly
  read-only: loose files are resolved relative to the game root, while
  settings, saves, logs, screenshots, prepared-pak caches and save states go
  to the normal writable `<save dir>/OpenBOR/<engine>/` directories. Loose
  files in a normal game folder also continue to work for `.pak` games.
* **Single-game ZIP** — a `.zip` containing exactly one game: one
  `.pak`/`.spk` file (optionally in a wrapper folder) or one `data/` tree
  (root or wrapper folder). The archive is never modified and nothing is
  written next to it. Extraction goes into a private cache:
  `<save dir>/OpenBOR/zipcache/<16-hex-archive-hash>/` (64-bit FNV-1a of the
  zip bytes). A `.complete` marker makes reuse safe; extraction is staged
  under `<hash>.partial-<pid>` and published by rename. Stale partial
  directories are removed and the cache is cleaned oldest-first to at most
  32 directories / 4 GiB. Limits: 8192 entries, 2 GiB per file, 4 GiB total,
  compression-ratio cap, only stored/deflated single-disk ZIPs (no encrypted
  entries, symlinks, ZIP64 markers or unsafe paths). If the archive contains
  more than one game or no recognizable game it is rejected with a clear
  message. Engine detection uses the original zip name for `[ob<build>]` hints
  and also scans adjacent executable build tags at the zip location and inside
  the extracted game tree.

Detection (`--detect-build`, `--detect-build-batch`, `--list-characters`,
`--extract-assets`) accepts folders and single-game ZIPs too. Adjacent
executable build tags are read from the folder itself for unpacked content and
from the zip's surrounding directory plus the extracted content tree for ZIPs.

### Licence file and `--licenses`

`LICENSES.txt` at the repository root contains the combined notice: OpenBOR /
FartsBOR / RomsetBOR BSD-3-Clause terms, the AnyBOR BSD-3-Clause notice and
the bundled dependency licences. The same text is embedded in all RomsetBOR
binaries and printed by `romsetbor.exe --licenses`. On first run (or when the
file is missing/outdated) RomsetBOR writes it to `<save dir>/LICENSES.txt`;
an identical existing file is left untouched. The game folder is never used
for this file.

Default keyboard (player 1), unchanged from earlier builds:

| Key | Action |
|---|---|
| Arrows | Up / Down / Left / Right |
| `A` | Attack (RetroPad Y) |
| `S` | Attack 2 (RetroPad X) |
| `Q` / `W` | Attack 3 / 4 (RetroPad L / R) |
| `Z` | Jump (RetroPad B) |
| `X` | Special (RetroPad A) |
| `Enter` | Start |
| `Right Shift` | Select (engine menus) |
| `Esc` | Quit |
| `F1` | Options/move list (pauses; save/load/slot/rewind entries and player 1-4 move list) |
| `F5` | Save game state to the active slot |
| `F6` | Select the next save-state slot (1-10) |
| `F7` | Load the active slot |
| Hold `Backspace` | Rewind while rewind is enabled (`--rewind`, `rewind=on` or F1 option) |

## Save states and rewind

`romsetbor.exe` has 10 per-engine save-state slots in
`<save dir>/OpenBOR/<engine>/Saves/state_slot_NN.rbst`, with F5 save, F6 next
slot, F7 load and F1 menu entries. Loading checks the engine id, original pak
hash/size and format version and refuses mismatches with an on-screen message.
Rewind is **OFF by default**; enable it with `--rewind` / `rewind=on` or the F1
option, hold `Backspace` (or `--rewind-key`) to step back about 3 seconds, and
release to resume.

Save states cover the seven main engines (`3711`, `4153`, `6391`, `7555`,
`7735`, `8025`, `8025_webm`) and full-build extra `6330`; other extra engines
report save states unavailable with no change to gameplay. The standalone
executable disables ASLR so states also work after restarting the program with
the same build and pak. Unpacked folders and ZIP games are supported too:
their state identity is a 64-bit hash of all loose files (or of the zip
archive), validated like the pak hash/size, and state files stay under the
normal writable `Saves/` directory.

A deliberately damaged PACK signature is repaired in memory when the directory
validates (version 0, contiguous exhaustive table, two verified GIF/PNG image
records), using a private cached copy under `OpenBOR/pakcache/` while the
original file stays untouched. An optional per-game `<game.pak>.ini` supports
`header_size`, `byte_range`, `word_swap`, `repair`, and `engine`/`build`
detection hints; sibling `<stem>.anybor` `[overrides] engine=` hints are also
recognised. See [savestates.md](savestates.md) for formats and limits.

## Controller database

At startup the host loads:

1. SDL's built-in controller database.
2. The bundled up-to-date `gamecontrollerdb.txt`, from the executable's
   directory or from the data/save directory.
3. Optional user mappings from `<save dir>/gamecontrollerdb_user.txt` and
   `<save dir>/user_gamecontrollerdb.txt`.

Files are applied with `SDL_GameControllerAddMappingsFromFile`. If no external
file is found, an embedded copy of the same database is used, so a lone
`.exe` still recognises common pads. Later files override earlier mappings for
the same GUID.

## Pad assignment

* GameControllers are players 1-4 in connection order by default.
* A player section with `guid=` locks that player to the device with that
  GUID. If the device is absent, that player falls back to connection order.
* Raw joysticks (arcade encoders and pads SDL does not recognise as
  GameControllers) are used when the player section defines a mapping for
  them (`button:`, `axis:`, `hat:`).
* Hot-plug is handled: `SDL_CONTROLLERDEVICEADDED`/`REMOVED` and
  `SDL_JOYDEVICEADDED`/`REMOVED` re-enumerate and re-bind by GUID.
* If the same physical pad is exposed by both XInput and DirectInput, the
  GameController instance is used and the raw duplicate is ignored. Two
  identical pads of the same type are kept as separate devices.

## `romsetbor_controls.ini`

The file is optional. Without it, the built-in RetroArch-style pad layout and
the fixed keyboard layout above are used.

### Sections

`[player1]` ... `[player4]` (also `[p1]` ... `[p4]`). Lines are
`key = value`; `#` and `;` start comments; UTF-8 BOM is accepted.

### Player keys

| Key | Value |
|---|---|
| `guid` | SDL GUID of the device. Colons/dashes are ignored; 32 hex digits. |
| `name` | Optional device name (diagnostics/documentation only). |
| `deadzone` | Axis deadzone, `0`...`32767`, or a percentage such as `25%`. Applies to raw joystick axes, GameController stick axes and analog D-pad movement. Default `12000`. |
| `analog_dpad` | `on`/`off`: left stick also moves Up/Down/Left/Right. Default: `--no-analog` state. |
| `up`, `down`, `left`, `right` | Movement actions. |
| `attack`, `attack2`, `attack3`, `attack4` | OpenBOR attack buttons (aliases `fire1`...`fire4`). |
| `jump`, `special` | Jump / Special (`fire5`, `fire6`). |
| `start` | Start. |
| `screenshot` | Screenshot. |
| `fast_forward` | Host fast-forward binding for this player (not an OpenBOR action). |
| `macroN_trigger` | Binding that starts macro `N` (`1`...`8`). |
| `macroN_sequence` | Actions and frame timing for macro `N`. |
| `macroN_name` | Optional macro name. |

An action line may contain several alternatives separated with `|` or `,`.
The action is active while any alternative is active.

### Binding syntax

| Syntax | Meaning |
|---|---|
| `gc:a`, `gc:b`, `gc:x`, `gc:y` | SDL GameController face buttons. |
| `gc:back`, `gc:start`, `gc:guide` | Back / Start / Guide. |
| `gc:leftshoulder` (`lb`, `l1`), `gc:rightshoulder` (`rb`, `r1`) | Shoulder buttons. |
| `gc:leftstick` (`l3`), `gc:rightstick` (`r3`) | Stick clicks. |
| `gc:dpup`, `gc:dpdown`, `gc:dpleft`, `gc:dpright` | D-pad. |
| `gc:leftx-`, `gc:leftx+`, `gc:lefty-`, `gc:lefty+` | Left stick axes. |
| `gc:rightx-`, `gc:rightx+`, `gc:righty-`, `gc:righty+` | Right stick axes. |
| `gc:lt`, `gc:lefttrigger`, `gc:rt`, `gc:righttrigger` | Triggers. |
| `button:3` (or `b3`) | Raw joystick button index. |
| `axis:2+`, `axis:2-` (or `a2+`) | Raw joystick axis with direction. |
| `hat:0:up` (also `down`, `left`, `right`, diagonals) | Raw joystick hat. |
| `key:a`, `key:space`, `key:left shift`, `key:f1` | Keyboard key (SDL key name). |
| `none` | Explicitly unbound. |

`js:` may prefix raw bindings (`js:button:0`) for clarity. Raw indices are
what SDL reports, not SDL GameController names.

### Macro syntax

`macroN_sequence` is a comma-separated list of `action[@start[:hold]]`:

* `action`: any action name above.
* `start`: frame offset from the trigger (default: end of the previous step).
* `hold`: frames the action is held (default `2`).

Example: `attack@0:2,attack2@6:2,special@12:3`.

Macros are off unless both `macroN_trigger` and `macroN_sequence` are set.
Triggers are edge-triggered; pressing again restarts the sequence.

### Example

```ini
# Player 1 on a specific controller, plus keyboard alternatives.
[player1]
guid=030000005e0400008e02000000000000
name=Xbox Wireless Controller
deadzone=25%
analog_dpad=on
up=gc:dpup|key:up
down=gc:dpdown|key:down
left=gc:dpleft|key:left
right=gc:dpright|key:right
attack=gc:x|key:a
attack2=gc:y|key:s
attack3=gc:lb|key:q
attack4=gc:rb|key:w
jump=gc:a|key:z
special=gc:b|key:x
start=gc:start|key:return
screenshot=gc:r3

# Arcade encoder on player 2: 6 buttons + stick as axes.
[player2]
deadzone=20%
up=axis:1-
down=axis:1+
left=axis:0-
right=axis:0+
attack=button:0
attack2=button:1
attack3=button:2
attack4=button:3
jump=button:4
special=button:5
start=button:6

# A macro: forward, forward, attack (a simple dash attack helper).
[player3]
guid=03000000c82d00000031000000000000
macro1_trigger=gc:guide
macro1_name=Dash attack
macro1_sequence=right@0:2,right@2:2,attack@4:2
```

## Gameplay options

### Real gameplay test

```sh
romsetbor.exe "game.pak" --gameplay-test out\gameplay.json --gameplay-seconds 60 --gameplay-exit
```

The test forces `--skip-intro` and `--auto-start`, picks the first character, and auto-plays
walk/attack/jump on stage 1. It passes only when a level ran for at least 30 seconds with
entities and frames advancing. It records the last `Level Loaded` level, the gameplay seconds,
the maximum entity count, and the failure point. A black screen for 3 s, a frozen screen for
5 s, a return to title/select, a game over before 30 s, an engine exit or 5 s without a frame
fail the test. The result is one JSON object plus a `ROMBOR_GAMEPLAY_JSON` stderr line.

### Cheats

`--allow-cheats` (or `allow_cheats=on`) makes an engine ignore the mod's
`nocheats` directive so the engine's own Cheats menu/options stay available
(infinite lives, credits, health, multihit, etc., as that engine implements
them). It does not enable individual cheats automatically; use the in-game
menu. The mod files are never modified.

The direct cheats are separate flags and are applied by the engine itself, so
they work with every mod and do not depend on a Cheats menu:

| Flag / key | Effect |
|---|---|
| `--cheat-lives` / `cheat_lives=on` | Lives stay at the highest value seen (or the level-set maximum). This is a hold, not a raise: a counter already at its maximum stays there, so a test must check that lives never fall, not that the number grows. |
| `--cheat-credits` / `cheat_credits=on` | Credits stay at `CONTINUES` / the level-set maximum. |
| `--cheat-health` / `cheat_health=on` | Player health is restored to the model maximum each frame. |
| `--cheat-onehit` / `cheat_onehit=on` | Enemies are kept at 1 HP, so the first hit kills them. |

Support:

| Engine | Direct cheats | Unlock secrets | Start as | List characters |
|---|---|---|---|---|
| 3711 | yes | yes | yes | yes |
| 4153 | yes | yes | yes | yes |
| 6391 | yes | yes | yes | yes |
| 7555 | yes | yes | yes | yes |
| 7735 | yes | yes | yes | yes |
| 8025 | yes | yes | yes | yes |
| 8025_webm | yes | yes | yes | yes |
| extra builds (4432-7530) | not available (logged) | not available (logged) | not available (logged) | yes |

If a mod script keeps writing lives or health back below the target, the engine
logs `cheat blocked by script: lives/health (player N)` and a machine-readable
line:

```text
ROMBOR_CHEAT_JSON {"cheat":"lives","status":"blocked_by_script","player":1}
```

`--cheat-status <file>` appends `cheat_state` JSON lines (once per second) with
`character`, `lives`, `credits`, `health`, `max_health`, `enemies`,
`enemies_at_one`, `onehit_kills`, `playable` and `secret_selectable`. Romset
Studio and the hidden tests read these lines.

### Move macros

Per-game one-button specials use a read-only `<game>.macros.json` next to the
pak, or `--macros <file>` (`macros=<file>` in `romsetbor.ini`) to override it.
Entries select a physical trigger (gamepad button/combo or `key:<name>`),
player 1-4, optional character model (case-insensitive) and a sequence of
OpenBOR tokens with optional frame delays; `F`/`B` resolve against the
character's facing on every injected step and the sequence is fed into the
engine's normal `com`/`check_combo` input history. Macros are disabled in
menus/cutscenes/replay, require physical input and do nothing when no file is
present. `--macro-test` (`macro_test=on`) writes `ROMBOR_MACRO_JSON` config,
warning, trigger, per-frame inject and recognised `special` lines to
`OpenBorLog.txt` and stderr. See [macros.md](macros.md) for the full file
format and examples.

### Characters

* `--unlock-secrets` (`unlock_secrets=on`) sets `allow_secret_chars`, removes
  the clear-count gate for character selection, and loads `know` character
  models so secret/hidden `type player` models appear on the select screen.
  Enemies, items, props and effects are never made selectable.
* `--start-as <character>` (`start_as=<character>`) matches the model name or
  the `models.txt` alias, loads it when it is a `know` model, writes it into
  the skip-select slot and starts P1 with it. If it is not a playable model,
  the normal select screen is used and the attempt is logged. The special
  value `--start-as random` picks a truly random selectable player model using
  a fresh per-run seed (mix of PID and address) and logs the seed and chosen
  model; set `ROMBOR_START_AS_SEED=<n>` to reproduce a specific pick. The
  placeholder/randomizer model literally named `random` is not chosen.
* `--list-characters <pak|dir>` prints
  `{"source":...,"count":N,"characters":[{"name","alias","path","icon","secret","hidden","load"}]}`
  for every `type player` model; it reads `data/models.txt` and the model files
  without starting an engine.

### Skip intro and auto-start

`--skip-intro` skips the startup logo screen/scene and the mod's intro
scene(s). `--auto-start` simulates Start through the "press start" title
screen, main menu and mode/character selection, chooses the first playable
game mode (skipping scene-only sets), and drives level-based custom menus
(movement plus confirm/Attack/Start) until a real level starts. Combine both
for quick automated/diagnostic runs. Normal play is unchanged.

### Fast-forward

Hold `--fast-forward-key` (default `Tab`) to run the engine at `--ff-speed`
times normal speed (2-8, default 4). With `--ff-toggle` a press toggles it.
Audio is skipped while fast-forwarding. A pad/button binding can be added to a
player section:

```ini
[player1]
fast_forward=gc:back
# or: fast_forward=button:8 / key:f
```

### Quick exit

With `--quick-exit`, the quick-exit key (default `Esc`) saves settings and
closes immediately. Holding Select+Start on a pad for 2 seconds does the same.
The quit menu and exit/credits outro are skipped. `--quick-exit-key` changes
the key (SDL key name).

### Outro and endings

* `--skip-outro`: skip the quit/credits outro where the engine has one.
* `--skip-endings` (off by default): skip trailing cut scenes after the last
  playable level, the final Hall of Fame and credits/ending screens. Stage
  "complete" screens during normal play are not changed.

## Translation (`--translation`)

The translation file is UTF-8 text, one entry per line:

```ini
# original displayed text = replacement
PRESS START = APPUIE START
Start Game = Jouer
Quit = Quitter
Hello\=World = Bonjour\=Monde
Line1\nLine2 = Ligne1\nLigne2
```

* Split on the first unescaped `=`.
* Escapes: `\=` (`=`), `\n` (newline), `\r`, `\t`, `\s` (space), `\\`,
  `\#`, `\;`.
* Optional sections `[scene]` and `[script]` are accepted. Entries from those
  sections override a global entry with the same key; the engine hooks apply
  the merged table at display time.
* Unmatched text is unchanged.
* Non-ASCII characters in a matched replacement are transliterated to the
  font's ASCII charset (accented Latin letters, smart quotes, dashes,
  ellipsis, common currency/punctuation marks). Unknown code points become
  `?`.

Translation is applied at the engines' final text drawing functions, so it
covers menu text, scene/level text, `font_printf`/`screen_printf` output,
script `drawstring`/`drawstringtoscreen` and `settextobj` level text. Text
width/centering calculations use the translated text where the engine routes
them through the font-width path.

`--dump-text <file>` records every distinct pre-translation string actually
measured/drawn, one per line, with `\\`, `\n`, `\r`, `\t` and `\=`
escaped. The file is also valid input material for a translation table.

### Engine support

| Engines | Cheats | Skip intro / auto-start | Translation / dump | Endings / outro |
|---|---|---|---|---|
| 3711, 4153, 6391, 7555, 7735, 8025, 8025_webm | yes | yes | yes | yes |
| other builds in `romsetbor_full.exe` | not available | 6330 only (others not available) | not available | not available |

For unsupported builds RomsetBOR logs a "not supported by this build" warning
and continues normally.

## Video, OpenGL and GLSL presets

Windows release builds link SDL2 statically and do not need `SDL2.dll`.
Linux x64 and macOS BETA builds use the system SDL2 and OpenGL libraries.

`--video-driver auto` (default) creates an OpenGL 3.x-compatible context when
possible and falls back to the SDL renderer. `sdl` forces the old renderer;
`gl` asks for OpenGL and still falls back to SDL if context creation fails.
The OpenGL context is requested as GL 3.0 compatibility (then 2.1 fallback)
because the curated libretro GLSL shaders use compatibility GLSL. The exact
driver/version is written to the log.

### Shader presets

Presets are libretro `.glslp` files. Supported features:

* multiple passes and per-pass `shaderN`
* `filter_linearN`
* `scale_typeN` / `scale_type_xN` / `scale_type_yN` with `source`,
  `viewport`, `absolute`
* `scaleN`, `scale_xN`, `scale_yN`
* `wrap_modeN`
* `srgb_framebufferN`, `float_framebufferN` (with RGBA8 fallback)
* `mipmap_inputN`
* `aliasN`
* `textures = ...` LUTs with `_linear`, `_wrap_mode`, `_mipmap`
* `#pragma parameter` defaults and preset parameter overrides
* common RetroArch uniforms (`MVPMatrix`, `FrameCount`, `FrameDirection`,
  `OutputSize`, `TextureSize`, `InputSize`, `OriginalSize`,
  `UpscaleFactor`, `OriginalAspect`, `Time`) and `Texture`/`Source`,
  `OrigTexture`, `PassN`, `PassPrevN` samplers where the name is active.

True previous-frame feedback is not implemented (`feedback_pass` is logged and
`PassPrevN` uses the current-frame pass output when possible). A preset that
fails to compile logs the compiler error and the renderer falls back to plain
scaling.

### Bundled presets

`shaders\` next to the executable contains:

| Preset | Type | Status |
|---|---|---|
| `sharp-bilinear` | sharp bilinear | compiles |
| `xbr-lv2` | xBR level 2 | compiles |
| `super-xbr` | super-xBR 2-pass + jinc | compiles |
| `scalefx` | ScaleFX 5-pass | compiles |
| `hq2x`, `hq3x` | hqx with LUT | compiles |
| `crt-easymode` | CRT | compiles |
| `crt-lottes` | CRT | compiles |
| `crt-geom` | CRT geometry | compiles |
| `crt-guest-dr-venom-fast` | CRT Guest family, 5-pass GL3 | compiles |
| `scanlines-simple` | simple scanlines | compiles |

Sources, upstream paths and licenses are listed in `shaders\LICENSES.md`; each
copied file keeps its original copyright/license header. `scanlines-simple`
is an original public-domain RomsetBOR shader. `crt-royale` was not shipped
because its 12-pass feedback chain needs true previous-pass/frame feedback;
`crt-guest-dr-venom-fast` is the curated GL3-friendly CRT Guest preset.

### Hotkeys

| Key | Action |
|---|---|
| `F3` | Cycle the bundled presets; a short notice shows the name. |
| `F4` | Toggle shader on/off; a short notice shows `ON`/`OFF`. |

### Preview

```sh
romsetbor.exe --render-preview input.png crt-easymode output.png
romsetbor.exe --render-preview input.png scalefx output.png 960 720
```

The command creates a hidden GL context, runs the preset chain once on the
input PNG, and writes the result. `[W H]` overrides the final output size.
No game pak and no controller setup are required.

## Capture, recording and asset extraction

### Screenshots and auto-capture

`--capture-dir <dir>` sets the output directory (default `<save dir>/captures`).
`F12` writes a timestamped native PNG (`screenshot-YYYYMMDD-HHMMSS.png`).
With `--capture-shader` the GL post-shader output is captured when available.

`--auto-capture title,select,gameplay,gameover,stage` automatically drives the
game with synthetic input (also enabled by `--skip-intro`/`--auto-start`) and
writes one best candidate per requested state:

* `title.png`, `select.png`, `gameplay.png`, `gameover.png`, `stage.png`
* `capture.json` with `state`, `file`, `frame`, `score`, `entities`, `width`,
  `height`, `engine`

Candidates are scored by luma variance, histogram spread, frame difference and
entity count; black/near-uniform/fading/loading frames are rejected. Gameplay
starts with an auto-play phase (`--capture-play-seconds`, default 20), selecting
the first character, walking right and attacking. `--capture-exit` closes the
game when all requested states are done or the timeout/grace period expires.

`--capture-timeout <sec>` overrides the auto-capture timeout. The defaults are
90 s total and a 30 s game-over wait after auto-play; when the option is given,
both the total timeout and the game-over wait use that value. Timeouts save the
states collected so far and log `capture: timeout ...` or
`capture: gameover did not occur within ...`.

`--capture-force-gameover` makes `gameover.png` reachable without relying on
the auto-play bot dying: once the gameplay candidate is collected (or the
gameplay capture time elapses when gameplay is not requested), the engine is
asked to end the current level as a game over (lives/credits cleared, player
entities killed; newer engines use their native force-gameover path). The
capture state/stability window is reset for the game-over screen. During
`stage` and `gameover` capture the synthetic Start/confirm/A presses are held
back until the state picture has been collected (short stage/mode screens can
last only about 60 frames and game over closes on any button). Stage/mode menu
levels (custom menu sets whose level file or branch is named `menu` or `sel`)
are reported as `stage`; title levels (named `title`) stay `title`. Stage
screens need 3 stable offers instead of 5 so short menus are captured. Dark
game-over screens (for example a dark background with bright text) are accepted
when they have real contrast; blank/fade frames are still rejected.

State detection is implemented for engines 3711, 4153, 6391, 7555, 7735,
8025/8025_webm; other engines do not auto-capture.

### Video recording

`F9` starts/stops recording. `--auto-clip <seconds>` starts automatically from
the title/attract; `--auto-clip-gameplay` waits for gameplay after auto-play.
The MP4 is written to the capture directory. Frames are sent as raw RGB24 and
audio as interleaved s16 PCM to ffmpeg (Windows: video on stdin, audio through
a named pipe). Native frames are recorded by default; `--record-shader` records
the GL post-shader output.

The recorder prefers `libx264` (H.264, veryfast, CRF 20) and falls back to the
LGPL `libopenh264` encoder with a target bitrate when the installed ffmpeg has
no x264. AAC audio is used in both cases. Fast-forward pauses recording.
If ffmpeg is missing, F9/auto-clip log an error and the game continues.

`--ffmpeg <path>` can point at an `ffmpeg.exe`. Without it RomsetBOR searches
`tools/ffmpeg/ffmpeg.exe` (repo layout), next to the executable under
`tools/ffmpeg/`, then `PATH`.

### Asset extraction

```sh
romsetbor.exe --extract-assets "game.pak" out-assets
romsetbor.exe --extract-assets "games\MyGameFolder" out-assets
```

Paks are opened read-only via their file table. The extractor exports PNGs for
images under `data/bgs` and `data/scenes`, images whose names contain
`logo`/`title`, and image paths referenced by `icon`, `select`, `selectimage`,
`portrait`, `image` and `background` lines in text/model files. GIF/BMP/JPEG/
TGA/PSD inputs are decoded and re-encoded as PNG with `stb_image`. A JSON
manifest (`assets.json`) lists `type`, `source`, `output`, `width`, `height`
and `bytes`. Folders are scanned recursively; pak contents are never modified.

## Designed-build detection (`--detect-build`)

```sh
romsetbor.exe --detect-build "game.pak"
romsetbor.exe --detect-build "games\MyGame"
romsetbor.exe --detect-build-batch "OpenBor" detect.json
```

`--detect-build` reads the mod without starting an engine: `data/models.txt`,
`data/levels.txt`, every referenced/standard model file, level and scene
files, `menu.txt`, `video*.txt`, `lifebar.txt`, referenced animation/special
scripts, and every `.c`/`.h` script in the game. It prints JSON to stdout.

The vocabularies are generated from the engine sources by
`tools/gen_detect_tables.py`: the four `createXxxCommandList` tables in each
engine's `commands.c`, its menu/video/lifebar parser commands, and its script
builtin/constant/property lists. No hand-maintained command list is used.
Tokens are grouped as `models_txt`, `model`, `level`, `level_order`,
`script_function`, `script_constant`, `script_property`, `menu_video`.

For every engine in the executable's build the JSON contains:

* `unknown_count` and `unknown_by_category`
* `unknown_examples` (up to 10, as `file:line: category 'token'`)
* `fatal_risk` — unknown script functions (the script compiler stops the load);
  unknown text commands are warnings, not fatal
* `known_features_used` — high-level features the engine understands
  (`scripts`, `animation_scripts`, `attack_boxes`, `freespecials`,
  `followups`, `spawn`, `groups`, `at`, `backgrounds`, `scroll`, `palette`,
  `music`, `level_order`, `menu_config`, `constants`, `properties`,
  `webm_video`, `fab_scripts`)

The report also contains:

```json
"hints": {
  "log_build": 6391, "log_source": ".../Logs/OpenBorLog.txt",
  "exe_build": 6391, "exe_source": ".../Game.exe",
  "name_tag": 4453,  "name_source": "Game [V3.0 build 4453].pak"
},
"recommended": { "engine": "6391", "build": 6391,
                 "confidence": 95, "reason": "..." }
```

Hints come from a nearby `Logs/OpenBorLog.txt`, a nearby OpenBOR executable's
version strings, and `[obNNNN]`/`build NNNN` in the pak or folder name.

Recommendation rule:

1. A strong log/exe/name hint wins when that engine is present and has no
   fatal risk and at most 5 unknown items. If the exact hinted build is not in
   this executable (main vs full build), the nearest newer available engine
   that still accepts the mod is used, then the nearest older one.
2. Otherwise the engine with the fewest fatal-risk unknowns wins, then the
   fewest unknown items.
3. On a tie the **newest** engine is chosen (the one whose feature set covers
   the mod). `--auto-legacy` (or `auto_legacy=on`) restores the old
   oldest-on-a-tie rule and keeps auto-detection to the main engines.

The same rule is used by `--engine auto`. In a full build (`romsetbor_full.exe`)
the extra engines are considered by auto-detection; if the chosen extra engine
cannot load the game, RomsetBOR falls back to the main engines only (extras are
never a blind fallback).

Batch mode scans the immediate loose `.pak` files and the game folders below
the given folder. Game folders may be unpacked (`data/models.txt`) or packed
(`Paks/*.pak`); hints are taken from the game folder. It writes one JSON file
with every result, the elapsed time and a `distribution` array
(`engine`, `count`). Parsing is cached in memory per source identity (FNV hash
of path, size, mtime and the first 64 KiB) so repeated or duplicated paks do
not get parsed again.

Detection is read-only. Non-standard/encrypted containers (for example the
`SPAK` variant used by a few games) are reported as errors; the standard
OpenBOR `PACK` format is supported.

## In-game helpers

| Key | Helper |
|---|---|
| `F1` | Pause and show the RomsetBOR options menu and the current player's character move list. Press again to resume. |
| `Up` / `Down`, `Enter` | In the F1 options menu: select and activate Check for updates, Check at startup or Rollback last update. |
| `1`...`4` | While the F1 overlay is open, select the player whose move list is shown. |
| `F2` | Toggle the last-input strip (last 12 inputs per player). |

The F1 move list reads the loaded character model's `com` / `freespecial`
definitions (`com` input sequences and target animation), plus the
animation's `cancel` flags, through a small per-engine getter. Implemented for
engines 3711, 4153, 6391, 7555, 7735 and 8025 (including 8025_webm). Other
engine builds show "Move list not available for engine <id>".

The helper overlays use a built-in 5x7 font; no SDL_ttf or external font is
required.

## Self-update (Windows only)

Self-update is implemented in the Windows standalone executable
(`romsetbor.exe`, `romsetbor_full.exe`) and uses the bundled
`romsetbor-updater.exe`. Linux and macOS BETA builds compile self-update out:
they build no updater helper and hide the update entries and startup check.

The F1 options menu has three self-update entries (hidden/disabled when the
engine was started by Romset Studio, detected with `ROMSET_STUDIO_LAUNCH=1` or
`--studio-launch`):

* **Check for updates** reads
  `https://api.github.com/repos/emperorgr/RomsetBOR/releases/latest` (the API
  base can be overridden with `ROMSETBOR_UPDATE_API_BASE`, or
  `RS_UPDATE_API_BASE`; this is what the tests use), shows the installed and
  latest version plus the release notes, and asks **Yes/No** before downloading.
* **Check at startup** toggles `check_updates_at_startup` (default **OFF**). The
  setting is stored in `romsetbor.ini` with only that line added/replaced; no
  other config line is touched. A startup check only reads release metadata and
  shows an "Update available" notice; it never downloads or installs.
* **Rollback last update** restores the newest folder under
  `backups\updates\<timestamp>\`.

The release format matches Romset Studio's auto-update contract: a Windows x64
engine zip (`romsetbor-windows-x86_64.zip`, or another RomsetBOR/FartsBOR
Windows x64 zip) plus `SHA256SUMS.txt` (or a `<asset>.sha256` asset). A missing
hash or a SHA-256 mismatch refuses the update before any engine file is touched
or backed up. The zip is extracted to `updates_tmp\` after validating every
path; entries for `Saves`, `captures`, `OpenBOR`, `paks`/games, `.pak` files or
`romsetbor.ini`/`romsetbor_controls.ini` are refused.

`romsetbor-updater.exe` (shipped next to the engine executable) is started
hidden with the current process id. It waits for the engine to exit, copies the
current engine files (`romsetbor*.exe`, `.dll`, `.info` and every file that
will be replaced) to `backups\updates\<timestamp>\` and swaps the staged files
in, then optionally relaunches the engine. The backups are kept; rollback uses
the same helper after the engine exits. Games, paks, `Saves\`, `captures\`,
`OpenBOR\` user data and the config file are never modified by an update or a
rollback.

CLI diagnostics for automation/tests:

```sh
romsetbor.exe --check-updates       # print JSON metadata, no download
romsetbor.exe --install-update      # verify/download/stage + start helper, exit
romsetbor.exe --rollback-update     # restore newest backup via helper, exit
romsetbor.exe --update-menu-dump    # show menu state / UPDATES_DISABLED
romsetbor.exe --config romsetbor.ini --save-check-at-startup on
```

## `--list-pads` JSON

```json
[
  {"index":0,"name":"Xbox Wireless Controller","guid":"030000005e0400008e02000000000000","type":"gamecontroller","buttons":15,"axes":6,"hats":0,"player":1},
  {"index":1,"name":"Generic USB Joystick","guid":"03000000...","type":"joystick","buttons":12,"axes":4,"hats":1,"duplicate_of":0}
]
```

Fields: `index`, `name`, `guid`, `type` (`gamecontroller`/`joystick`),
`buttons`, `axes`, `hats`, optional `duplicate_of` (ignored duplicate) and
optional `player` (assigned player 1-4).

## `--pad-test`

Opens a 960x640 diagnostics window showing, for up to eight devices:

* device index, type, name, GUID and button/axis/hat counts;
* live raw state (pressed button indices, non-zero axis values, hat
  directions);
* if assigned, the mapped actions and the RetroPad bitmask.

Esc (or closing the window) exits. Useful for Romset Studio diagnostics.

## Compatibility notes

* The engine's own in-game Controls menu still works: the host feeds one
  RetroPad bitmask per port, plus Select for engine menus. There is no second
  SDL input path inside the engine.
* When a player section maps actions, those mappings decide gameplay; the
  engine's menu can still rebind the RetroPad slots and Select remains
  available. Without a controls file the legacy layout is unchanged.
* `--no-analog` only changes the default; `analog_dpad=on` in a player
  section keeps stick movement for that player.
