# Gamepad shortcuts

Everything a function key does in `romsetbor.exe` can be done from a gamepad.
By default: **hold Back (Select) and press another button.**

| Function | Key | Default on an Xbox-style pad |
|---|---|---|
| Menu | F1 | Back + X |
| Input strip | F2 | Back + D-pad Down |
| Next shader | F3 | Back + Y |
| Shader on/off | F4 | Back + B |
| Save state | F5 | Back + RB |
| Next slot | F6 | Back + D-pad Right |
| Load state | F7 | Back + LB, **held** for a moment (0.6 s) |
| Record video | F9 | Back + left stick click |
| Fullscreen | F11 | Back + D-pad Up |
| Screenshot | F12 | Back + right stick click |
| Fast-forward | Tab | Back + RT (while held) |
| Rewind | Backspace | Back + LT (while held; rewind must be on) |
| Quit | Esc | Back + Start, **held** 1.5 s |

## How the buttons behave

* While Back is held, no other button of that pad reaches the game.
* Back alone still works as the game's Select/Back: the game gets a short press
  when you let it go. It does not see Back being held down.
* A button used for a shortcut, or used in the F1 menu, reaches the game again
  only after you let go of it.
* Any connected pad can use the shortcuts. Modifier and button must be on the
  same pad. Pads can be plugged in and out at any time.

## In the F1 menu with a pad

D-pad or left stick move, **A** chooses, **B** goes back, Start closes.

## F1 > Gamepad shortcuts

Choose a line, press A, then press one button, or hold the modifier and press a
second button. You have 8 seconds. To cancel, wait, hold B for a second, or
press Esc. **X** (or Delete) clears a line.

* **Modifier button**: change which button is held for combinations.
* **Save changes for**: all pads, or only pads of the type you are using. A
  joystick that SDL does not know is always saved for its own type.
* **Reset all to defaults** removes every shortcut setting.

A combination does one thing: giving it to a second function takes it from the
first, and the page says so. A single button that the game also uses is
accepted with a warning, and the game then stops receiving it. A button the pad
has in addition (Guide, Misc, paddles, touchpad) is listed at the bottom; none
is used unless you choose it. Windows may keep the Guide button for itself.

## Joysticks SDL does not know

They have numbers instead of names, and no standard layout. The defaults guess
that button 8 is Select and button 9 is Start: 8 is the modifier, then 0 menu,
1 shader on/off, 3 next shader, 4 load, 5 save, 6 rewind, 7 fast-forward,
9 quit, 10 record, 11 screenshot, hat up/down/right for fullscreen, input
strip and next slot. In the menu button 0 chooses, 1 goes back, 2 clears. If
your stick is laid out differently, open the page with the keyboard (F1) and
set the modifier first.

## Settings in romsetbor.ini

    pad_modifier=gc:back
    pad_save_state=mod+gc:rightshoulder
    pad_screenshot=gc:paddle1
    pad_quit=none

Names: `menu`, `inputs`, `shader_next`, `shader_toggle`, `save_state`,
`next_slot`, `load_state`, `record`, `fullscreen`, `screenshot`,
`fast_forward`, `rewind`, `quit`, and `modifier`. Values use the syntax of
`romsetbor_controls.ini` (`gc:a`, `gc:lefttrigger+`, `button:3`, `axis:2+`,
`hat:0:up`), `mod+` in front for a combination, or `none`. For one pad type put
its GUID (see `--list-pads`) in the name: `pad_<guid>_save_state=...`. A value
that cannot be read is reported and the default is used.

## Older settings

* `fast_forward=` in `romsetbor_controls.ini` still works, next to the
  shortcut. If it is the modifier (`gc:back`), holding it still fast-forwards.
* An `exit=` combination in the controls file still works with `--quick-exit`.
  The built-in Select+Start of quick exit is now the "Quit" shortcut: it quits
  after 1.5 s (it was 2 s), and clearing or remapping "Quit" changes it.
* Without `--quick-exit`, holding Back + Start now quits; before, it did
  nothing.

## Where shortcuts are off

Netplay, attract, replay, capture, recording options, gameplay test and macro
test runs: every button goes to the game as before.

The libretro cores have no shortcuts of their own. Use RetroArch's hotkeys.

`ROMSETBOR_INPUT_LOG=1` prints what the game receives from the pads.
