# The "save states question"

Not every engine can do save states (F5 / F7). When the engine about to be used
cannot, and another engine that suits the game can, RomsetBOR asks before the
game loads:

> **SAVE STATES**
> Do you want save states for this game?
> Yes: engine X, with save states
> No: engine Y, best match
> Saves are per engine; switching can hide old ones.

* Up/Down choose, Enter / Space / A / Start confirm. Y and N answer directly.
* Esc, Backspace, B or Back: "not now". The chosen engine is used and you are
  asked again next time.
* The default is **No**, unless the game's saves are only on the Yes engine.
  An extra line then says which answer keeps them.

Most games already use an engine with save states, so they open with no
question. A build with only the seven main engines never asks, because all of
them have save states.

## Your answer counts as your choice of engine

The answer is stored together with the engine it stood for, and that engine is
used from then on, without asking. It goes before the known-game table, the
game database lookup, LNS content detection and detection (and the known-game
saved-progress rule), so later saves do not change it.

These still go before a stored answer: `--engine` / `engine=`, an engine tag in
the file name, and `<game>.pak.ini` / `.anybor`.

If the stored engine can no longer load the game, RomsetBOR goes back to its
normal choice, records the failure and does not ask again. The same happens if
the program ends while the Yes engine is loading.

**F1 > Reset save-state choices** forgets every answer.

## The setting

F1 > `Save-state question`, config key `save_state_question`, or
`--save-state-question <ask|always|never>`. A change made in F1 applies from the
next game start.

| Value | Meaning |
|---|---|
| `ask` (default) | ask as described above |
| `always` | take the save-state engine without asking. It is remembered like a Yes, so turning the setting off later does not hide the saves made meanwhile. A stored No is overridden while `always` is on, and kept |
| `never` | never ask. Stored answers still apply |

## When nothing is asked

* The engine was chosen by you (see the list above).
* Netplay, attract, replay, capture, recording, clips, gameplay test, macro
  test, `--detect-build`, and hidden, minimised or dummy windows. Stored answers
  are not used in these runs either.
* No other engine is rated compatible by detection, so there is nothing
  trustworthy to offer.
* A game with videos or FAB script calls is only offered an engine that can run
  them.

Romset Studio normally passes an engine, so its launches do not ask.

## Where answers are kept

`save_state_choices.txt` in the save folder, one line per game:
`<answer> <engine>`, a tab, then the game's key. The key is the fingerprint of
the `.pak` (so renaming or moving it keeps the answer), or the full path for
folders and other content without one. Damaged lines are ignored.

## libretro cores

There is no question. The core option **Prefer an engine with save states**
(`openbor_prefer_save_states`, off by default) does the same choice when the
engine option is `auto`. It remembers nothing. RetroArch save states are
described in [savestates.md](savestates.md).

In the current full build all 43 engines support save states, so the question
does not appear in normal use; it remains active for any engine or build
without state support.
