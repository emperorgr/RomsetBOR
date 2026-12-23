# Real gameplay capture

RomsetBOR's auto-capture (`--auto-capture`) and automated video snap
(`--auto-clip-gameplay`) detect real play instead of treating every loaded
level or cutscene as gameplay. Capture also keeps the bot alive while it
records, without changing the game's own files.

## Engine support

Real gameplay detection is implemented for the seven main engines

* `3711`, `4153`, `6391`, `7555`, `7735`, `8025`, `8025_webm`

and for `6330` in the full build. Engines without the detailed capture hook
fall back to the older screen-state heuristic.

## Gameplay detection

A frame is counted as real gameplay only while all of these are true:

* The loaded level is a real playable stage: `level->type` normal (`0`) or
  bonus (`1`) and its level/entry/branch/set name does not say title, menu,
  select, character select, options, intro, cutscene, credits, ending,
  world map, stage/mission select, tutorial, training, practice or how-to.
  This includes menus/title screens implemented as ordinary levels (for
  example `data/levels/intro.txt` title levels; `levels.txt` entry type 1/2/3
  is also rejected).
* `currentScene` is not playing and no textbox/dialogue (`textbox`) is active.
* A player entity (`player[p].ent`) exists, is a live `TYPE_PLAYER`, is
  controllable (not dead, not frozen, `disablekeys == 0` on engines that have
  it), and has **actually responded to input** on this level: while input was
  pressed its position moved or its animation state changed. Existence and
  `disablekeys == 0` alone are no longer enough.
* The HUD/life bar is visible for that playable level (not a screen/cutscene/
  text level, player entity present, and no game-over/select/title screen).
* An enemy that can neither move (`nomove` / no walk speed or walk animation)
  nor attack (no animation that hits, throws or spawns), such as a standing
  dummy on a select screen or a punching bag, does not count until it has
  really damaged the player. Being hit by the player or merely touching the
  player does not count.
* At least one live enemy (`TYPE_ENEMY`, not a player, alive with health > 0)
  has a drawable sprite on its current animation frame (`sprite >= 0`, not
  `frame none`) and is inside the screen bounds (camera
  `advancex`/`advancey` + visible resolution). Scripted timer/helper enemies
  such as The Suffering in Me's `Fake` (`frame none`, `@cmd killme`) and
  invisible marker entities are not enemies for this test.
* Tutorial/training/practice/how-to stages are classified and reported
  separately (`level_training`, `training_only`); they never count as a normal
  real fight.

The engine reports these details through `fb_engine_get_capture_info()` (see
`common/fb_state_impl.h` and `common/fb_state.h`): `level_playable`,
`level_menu`, `level_intro`, `level_worldmap`, `level_training`,
`level_entry_type`, `input_active`, `input_response`, `enemies_visible`,
`real_fight` in addition to the earlier fields. Gameplay-frame counters,
screenshot offers and the video-snap trigger all use the full predicate, so
frames in menus, character select, title screens, intros, text scenes,
cutscenes, tutorial-only stages, invisible timer-enemy intros and enemy-free
walking do not start a capture.

## Auto-play until the fight

With `--auto-capture gameplay` (or `--auto-clip-gameplay`) the bot:

1. Presses Start/Attack to skip logos, intros, title screens, text scenes and
   dialogue.
2. Picks the first character on select screens (Left/Up then Start) and
   confirms stage/mode menus with Start.
3. Once a normal level with a controllable player and HUD is active, walks
   forward (screen-left on `SCROLL_LEFT` levels using `direction left` or
   `leftright`; sweeping depth slightly to get around platforms/obstacles) and
   attacks, keeping advancing until an enemy is alive on screen and the fight
   has started. When the player stops moving for ~1.5 s with no enemy on
   screen, the bot flips direction and keeps searching with periodic attacks,
   so interactive world-map/mission-select stages (for example GI JOE's
   `World_Map`) and enemies behind the spawn are reached.
4. Keeps auto-playing during the screenshot window and while a video snap is
   recording.

There is no fixed auto-play time limit while progressing through title,
select, intros, text scenes and levels. The optional hard cap
`--capture-max-seconds <n>` defaults to `180` seconds. The old
`--capture-timeout <sec>` option still works: when explicitly given it caps
the total capture run and sets the game-over wait to the same value.
`--capture-play-seconds` remains accepted for compatibility and controls the
game-over-only force and give-up timing.

A timeout or hard-cap end saves whatever candidates exist and logs
`capture: timeout after N s, saving available states`.

## Extended auto-play

The routine above runs first and unchanged. The test player tries other inputs
only when it is stalled (never in normal play):

* **Pause menu open** for 1.5 s: press Start to close it (the normal routine can
  pause a stage whose name says intro/menu and stay there).
* **Same level for 30 s** (20 s for an intro/menu level) without a fight: walk
  to the nearest enemy or end-of-level entity, otherwise mostly forward with
  lane changes, up/down for doors, now and then back; jump when blocked. In
  cutscenes, dialogue and select screens built as levels, press Attack, Start,
  Jump and Special one at a time with pauses.
* **Training stage for 25 s** when the game has more than one game mode: leave
  through the pause menu and start the next mode (up to 3 more). Training
  stages still never count as a fight.

A 60 s `--gameplay-test` leaves little time for this;
`--explore-extra-seconds <n>` (config key `explore_extra_seconds`, default 0)
extends the gameplay-test and capture limits only for runs that reached the
extended routine. `test/test_autoplay.py` checks it on synthetic mods.

## Gameplay screenshot

Real gameplay requires one second (60 consecutive frames) with the full
gameplay predicate true (normal level, controllable player, HUD and at least
one enemy on screen); the fight counter resets whenever no enemy is on screen,
so transient timer/helper enemies that vanish quickly (such as world-map
`delay` models) do not count as gameplay. Once the sustained fight is
detected, candidate frames are offered every 10 gameplay frames. The
screenshot is selected in the window about 1-2 seconds after the
fight starts (60-120 gameplay frames; offers continue up to 5 seconds if
needed). Frames are scored by luma variance, colour spread, frame difference,
entity count and enemy count. Blank, near-black (>=90% dark), mostly uniform,
faded/loading frames are rejected. The best stable frame in the window is
written as `gameplay.png`.

## Video snap

With `--auto-clip <seconds> --auto-clip-gameplay`, recording starts only once
real gameplay is detected (the same predicate above), while auto-play keeps
fighting. Exactly `N` seconds are sent to ffmpeg; the clip is stopped before
any game-over frame is written. If `--capture-force-gameover` is also
requested, the forced game over is delayed until the video snap has finished
so the snap is not truncated. Video-only capture runs still obey
`--capture-max-seconds` / `--capture-timeout` while waiting for gameplay.

## Capture-only invincibility and no saves

During an automated capture (`--auto-capture`, or `--auto-clip-gameplay`):

* god mode / infinite lives, credits and health are enabled in the engine
  (the same direct cheat hooks used by `--cheat-lives`/`--cheat-health`);
* `saveGameFile`, `saveHighScoreFile`, `saveScriptFile`, script
  `savefilestream`, `savesettings` and `saveasdefault` are suppressed so no
  score, high-score, progress, script file or game settings files are modified
  by the capture;
* normal play and `--gameplay-test` are unchanged, and save states (`F5`/`F7`
  and `--state-slot`) keep using their own host-side files.

## `capture.json`

`capture.json` stays a JSON array. Every requested slot now has an entry:
accepted slots include the existing fields plus the acceptance reason, and
missing/failed slots are written with a failure reason instead of being
omitted.

Accepted gameplay example:

```json
{
  "state": "gameplay",
  "file": "gameplay.png",
  "frame": 720,
  "score": 2760.7,
  "entities": 6,
  "width": 480,
  "height": 272,
  "engine": "7735",
  "accepted": true,
  "status": "accepted",
  "reason": "4 enemies on screen (6 entities), level 'data/levels/AVP/AVP12.txt'",
  "accepted_reason": "4 enemies on screen (6 entities), level 'data/levels/AVP/AVP12.txt'",
  "enemies": 4,
  "enemies_onscreen": 4,
  "level": "data/levels/AVP/AVP12.txt",
  "level_name": "data/levels/AVP/AVP12.txt"
}
```

Failed slot example:

```json
{
  "state": "gameplay",
  "file": null,
  "engine": "4153",
  "accepted": false,
  "status": "rejected",
  "reason": "timeout after 6 s: no enemy on screen in level 'data/levels/LEVEL1.txt' (0 alive elsewhere)",
  "failure_reason": "timeout after 6 s: no enemy on screen in level 'data/levels/LEVEL1.txt' (0 alive elsewhere)",
  "failure": "timeout after 6 s: no enemy on screen in level 'data/levels/LEVEL1.txt' (0 alive elsewhere)"
}
```

Failure reasons name the missing condition (menu/title/intro/world-map/
tutorial level, no normal level, scene/text active, player not
spawned/controllable/did not respond to input, HUD not visible, no visible
live enemy on screen) or say that the state was not reached / no usable frame
passed the fade and blank checks. When a requested gameplay capture is
rejected a diagnostic `gameplay_rejected.png` frame is written in the capture
directory (not listed as an accepted capture). Accepted gameplay entries also
carry optional `time_to_first_fight_ms`, `tutorial_seen` and `training_only`
fields.

## Gameplay test result

`--gameplay-test <json>` uses the same strict predicate and reports separately
(optional fields added; existing fields are kept for Romset Studio):

* `load_ok` — engine loaded and rendered frames.
* `reached_level` — a real playable level (not menu/title/select/intro/world
  map) was loaded with a player; tutorial levels count as a reached level and
  are flagged.
* `real_fight` (also `reached_gameplay` for existing consumers) — the strict
  real-fight predicate stayed true continuously for one second (60 frames).
* `time_to_first_fight_ms` — wall-clock milliseconds from test start to the
  start of that sustained real fight (`-1` when not reached).
* `training_only`, `tutorial_seen` — tutorial/training stage was seen and no
  normal real fight was confirmed (never reported as `Broken`).
* `gameplay_seconds` / `gameplay_frames` count strict real-fight time/frames.
  `--gameplay-stop-after-fight <sec>` optionally finishes early once a real
  fight has lasted that many seconds total (0 = as soon as the sustained fight
  is confirmed), so timing sweeps do not need to keep playing for the full
  `--gameplay-seconds`.

## Options

| Option | Default | Meaning |
|---|---|---|
| `--auto-capture <states>` | off | Capture `title,select,gameplay,gameover,stage`. Gameplay only counts real fights. |
| `--explore-extra-seconds <n>` | `0` | Extra time once the extended auto-play is in use. |
| `--capture-max-seconds <n>` | `180` | Hard cap for auto-play/capture until the fight; an active video snap adds its own length before exit. Config key `capture_max_seconds`. |
| `--capture-timeout <sec>` | not set | Explicit compatibility total timeout (also used as the game-over wait). |
| `--capture-play-seconds <n>` | `20` | Compatibility auto-play/game-over-only timing. |
| `--capture-force-gameover` | off | Force a game over after the gameplay shot (and after a video snap finishes). |
| `--capture-exit` | off | Exit when all requested screenshots and the video snap are done or timeout expires. |
| `--auto-clip <seconds>` | off | Record a clip; with `--auto-clip-gameplay` start only in real gameplay. |
| `--auto-clip-gameplay` | off | Wait for real gameplay before starting the auto-clip. |
| `--ffmpeg <path>` | auto | ffmpeg executable for clips. |
