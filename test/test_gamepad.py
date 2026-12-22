#!/usr/bin/env python3
"""Gamepad shortcuts, driven through SDL virtual pads (sqpad_shim.c).

  python3 test/test_gamepad.py --exe ./romsetbor [--shots <folder>]

Linux with Xvfb, xdotool, Pillow.
"""
import argparse
import os
import re
import sys
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sq_harness as h

A, B, X, Y, BACK, GUIDE, START, LS, RS, LB, RB, UP, DOWN, LEFT, RIGHT, MISC, P1 = range(17)
LT, RT = 4, 5
# RetroPad bits the game receives
SELECT, G_START, G_A_BUTTON, G_X_BUTTON = 1 << 2, 1 << 3, 1 << 0, 1 << 1
NAMES = ["menu", "inputs", "shader_next", "shader_toggle", "save_state", "next_slot", "load_state",
         "record", "fullscreen", "screenshot", "fast_forward", "rewind", "quit"]
ARGS = None


class Pads(h.Case):
    def start(self, *args, pads=("gc",), build=4153):
        game = self.game(build=build)
        r = h.Run(self, ["--save-dir", self.path("save"), "--video-driver", "sdl", *args, game],
                  env={"ROMSETBOR_INPUT_LOG": "1"})
        self.assertTrue(r.wait_for("Starting engine", 60), r.log()[-3000:])
        time.sleep(2)
        for slot, kind in enumerate(pads):
            r.pad("attach %d %s" % (slot, kind), pause=0.6)
        return r

    # -- helpers
    def down(self, r, b, slot=0):
        r.pad("btn %d %d 1" % (slot, b), pause=0.15)

    def up(self, r, b, slot=0):
        r.pad("btn %d %d 0" % (slot, b), pause=0.15)

    def tap(self, r, *buttons, slot=0):
        for b in buttons:
            self.down(r, b, slot)
            self.up(r, b, slot)

    def combo(self, r, b, mod=BACK, hold=0.15, slot=0):
        self.down(r, mod, slot)
        self.down(r, b, slot)
        time.sleep(hold)
        self.up(r, b, slot)
        self.up(r, mod, slot)

    def fired(self, r, name):
        return r.log().count("gamepad: %s\n" % name)

    def seen(self, r, since=0):
        """Every button bit the game was given after log position `since`."""
        bits = 0
        for m in re.finditer(r"input: P1 buttons ([0-9a-f]{4})", r.log()[since:]):
            bits |= int(m.group(1), 16)
        return bits

    def now(self, r):
        found = re.findall(r"input: P1 buttons ([0-9a-f]{4})", r.log())
        return int(found[-1], 16) if found else 0

    def ini(self):
        return self.read("save/romsetbor.ini")

    def keep(self, r, name):
        if ARGS.shots:
            os.makedirs(ARGS.shots, exist_ok=True)
            r.shot(os.path.join(ARGS.shots, name))

    def open_page(self, r, slot=0):
        self.combo(r, X, slot=slot)
        time.sleep(0.5)
        self.tap(r, *[DOWN] * 8, A, slot=slot)
        time.sleep(0.4)

    def goto(self, r, row, at=0):
        steps = row - at
        self.tap(r, *[DOWN if steps > 0 else UP] * abs(steps))

    # -- defaults
    def test_every_default_combination(self):
        r = self.start("--rewind")
        for button, name in ((DOWN, "inputs"), (Y, "shader_next"), (B, "shader_toggle"),
                             (RB, "save_state"), (RIGHT, "next_slot"), (LS, "record"), (LS, "record"),
                             (UP, "fullscreen"), (RS, "screenshot"), (X, "menu"), (X, "menu")):
            before = self.fired(r, name)
            self.combo(r, button)
            self.assertEqual(self.fired(r, name), before + 1, name + r.log()[-2000:])
        for axis, name in ((RT, "fast_forward"), (LT, "rewind")):
            self.down(r, BACK)
            r.pad("axis 0 %d 32767" % axis, pause=0.6)
            r.pad("axis 0 %d -32768" % axis, pause=0.2)
            self.up(r, BACK)
            self.assertEqual(self.fired(r, name), 1, name + r.log()[-2000:])
        self.assertEqual(self.seen(r), 0, "nothing may reach the game")
        self.assertTrue(r.alive())

    def test_load_and_quit_need_holding(self):
        r = self.start()
        self.combo(r, LB)
        self.combo(r, START)
        time.sleep(1.8)
        self.assertEqual((self.fired(r, "load_state"), self.fired(r, "quit")), (0, 0))
        self.assertTrue(r.alive())
        self.combo(r, LB, hold=1.0)
        self.assertEqual(self.fired(r, "load_state"), 1)
        self.down(r, BACK)
        self.down(r, START)
        r.p.wait(10)
        self.assertEqual(r.p.returncode, 0, r.log()[-2000:])
        self.assertEqual(self.fired(r, "quit"), 1)

    # -- what the game sees
    def test_modifier_alone_still_reaches_the_game(self):
        r = self.start()
        self.down(r, BACK)
        time.sleep(0.3)
        self.assertEqual(self.seen(r), 0, "held back until released")
        self.up(r, BACK)
        time.sleep(0.4)
        self.assertEqual(self.seen(r), SELECT)
        self.assertEqual(self.now(r), 0, "stuck")

    def test_no_button_is_stuck_or_leaks(self):
        r = self.start()
        self.tap(r, X)
        self.assertEqual(self.seen(r), G_X_BUTTON)
        mark = len(r.log())
        self.down(r, BACK)
        self.down(r, A)                 # not mapped: still withheld
        self.up(r, BACK)                # modifier let go first
        time.sleep(0.4)
        self.up(r, A)
        time.sleep(0.3)
        self.assertEqual(self.seen(r, mark), 0)
        self.tap(r, A)
        self.assertEqual(self.seen(r, mark), G_A_BUTTON)
        self.assertEqual(self.now(r), 0)
        # pressed before the modifier: it stays the game's, and no shortcut
        self.down(r, X)
        self.down(r, BACK)
        self.up(r, BACK)
        self.up(r, X)
        self.assertEqual(self.fired(r, "menu"), 0)
        self.assertEqual(self.now(r), 0)

    def test_buttons_used_in_the_menu_do_not_reach_the_game(self):
        r = self.start()
        self.combo(r, X)
        time.sleep(0.4)
        self.tap(r, DOWN, DOWN, UP)
        self.down(r, B)                 # resume with B and keep holding it
        time.sleep(0.6)
        self.assertEqual(self.seen(r), 0)
        self.up(r, B)
        self.tap(r, B)
        self.assertNotEqual(self.seen(r), 0)
        self.assertEqual(self.now(r), 0)

    # -- the page
    def test_page_remap_conflict_clear_reset(self):
        r = self.start()
        self.open_page(r)
        self.keep(r, "gamepad_page.png")
        # row 4 = save state -> a paddle
        self.goto(r, 4)
        self.tap(r, A)
        self.keep(r, "gamepad_capture.png")
        self.tap(r, P1)
        time.sleep(0.3)
        self.assertIn("pad_save_state=gc:paddle1\n", self.ini())
        self.keep(r, "gamepad_remapped.png")
        # next slot takes Back+Y from "next shader"
        self.goto(r, 5, 4)
        self.tap(r, A)
        self.combo(r, Y)
        time.sleep(0.3)
        self.assertIn("pad_next_slot=mod+gc:y\n", self.ini())
        self.assertIn("pad_shader_next=none\n", self.ini())
        self.assertIn("Y was taken from Next shader", r.log())
        self.keep(r, "gamepad_conflict.png")
        # a single button the game uses is accepted with a warning
        self.goto(r, 1, 5)
        self.tap(r, A, A)
        time.sleep(0.3)
        self.assertIn("The game uses A", r.log())
        self.assertIn("pad_inputs=gc:a\n", self.ini())
        self.keep(r, "gamepad_warning.png")
        self.tap(r, X)                  # clear the row
        self.assertIn("pad_inputs=none\n", self.ini())
        # the modifier alone cannot be a function
        self.tap(r, A, BACK)
        time.sleep(0.3)
        self.assertIn("Hold it and press a second button", r.log())
        # leave, use the new ones
        self.tap(r, B)
        self.tap(r, B)
        time.sleep(0.5)
        self.tap(r, P1)
        self.assertEqual(self.fired(r, "save_state"), 1, r.log()[-2000:])
        self.combo(r, Y)
        self.assertEqual((self.fired(r, "next_slot"), self.fired(r, "shader_next")), (1, 0))
        r.stop()
        # kept for the next start
        r = self.start()
        self.tap(r, P1)
        self.assertEqual(self.fired(r, "save_state"), 1)
        self.open_page(r)
        self.goto(r, 15)                # reset all
        self.tap(r, A)
        self.assertNotIn("pad_", self.ini())
        self.tap(r, B, B)
        time.sleep(0.5)
        self.tap(r, P1)
        self.assertEqual(self.fired(r, "save_state"), 1)
        self.combo(r, RB)
        self.assertEqual(self.fired(r, "save_state"), 2)

    def test_capture_can_be_cancelled(self):
        r = self.start()
        self.open_page(r)
        self.tap(r, A)
        self.down(r, B)
        time.sleep(1.6)
        self.up(r, B)
        self.assertIn("gamepad shortcuts: Cancelled", r.log())
        self.tap(r, A)
        r.key("Escape")
        self.assertEqual(r.log().count("gamepad shortcuts: Cancelled"), 2)
        self.tap(r, A)
        time.sleep(8.6)
        self.assertIn("No button pressed: unchanged", r.log())
        self.assertNotIn("pad_", self.ini())
        self.assertTrue(r.alive())

    def test_new_modifier_and_scope_per_pad_type(self):
        r = self.start()
        self.open_page(r)
        self.goto(r, 13)                # modifier
        self.tap(r, A, GUIDE)
        time.sleep(0.3)
        self.assertIn("pad_modifier=gc:guide\n", self.ini())
        self.goto(r, 14, 13)            # scope
        self.tap(r, A)
        self.goto(r, 4, 14)
        self.tap(r, A, P1)
        time.sleep(0.3)
        self.assertRegex(self.ini(), r"pad_[0-9a-f]{32}_save_state=gc:paddle1\n")
        self.tap(r, B, B)
        time.sleep(0.5)
        self.combo(r, RS, mod=GUIDE)
        self.assertEqual(self.fired(r, "screenshot"), 1)
        mark = len(r.log())
        self.tap(r, BACK)               # no longer the modifier: straight through
        self.assertEqual(self.seen(r, mark), SELECT)
        # a different kind of pad does not get the per-type setting
        r.pad("attach 1 gc Another Controller Model", pause=0.6)
        self.tap(r, P1, slot=1)
        self.assertEqual(self.fired(r, "save_state"), 0)
        self.tap(r, P1)
        self.assertEqual(self.fired(r, "save_state"), 1)

    # -- several pads, plugging
    def test_two_pads(self):
        r = self.start(pads=("gc", "gc"))
        self.down(r, BACK, 0)
        self.down(r, X, 1)
        self.up(r, X, 1)
        self.up(r, BACK, 0)
        self.assertEqual(self.fired(r, "menu"), 0, "a modifier only counts on its own pad")
        self.combo(r, RB, slot=1)
        self.combo(r, RB, slot=0)
        self.assertEqual(self.fired(r, "save_state"), 2)

    def test_unplug_while_held(self):
        r = self.start()
        self.down(r, BACK)
        self.down(r, START)             # quit is counting
        r.pad("detach 0", pause=2.0)
        self.assertTrue(r.alive())
        self.assertEqual(self.fired(r, "quit"), 0)
        r.pad("attach 0 gc", pause=0.8)
        self.down(r, A)
        r.pad("detach 0", pause=0.6)
        self.assertEqual(self.now(r), 0, "stuck after unplugging")
        r.pad("attach 0 gc", pause=0.8)
        self.combo(r, RB)
        self.assertEqual(self.fired(r, "save_state"), 1)
        self.tap(r, A)
        self.assertEqual(self.now(r), 0)

    # -- a joystick SDL does not know
    def test_unknown_joystick(self):
        r = self.start(pads=("joy",))
        self.combo(r, 5, mod=8)
        self.assertEqual(self.fired(r, "save_state"), 1, r.log()[-3000:])
        self.down(r, 8)
        r.pad("hat 0 0 2", pause=0.15)
        r.pad("hat 0 0 0", pause=0.15)
        self.up(r, 8)
        self.assertEqual(self.fired(r, "next_slot"), 1)
        self.combo(r, 0, mod=8)         # menu
        time.sleep(0.4)
        for _ in range(8):
            r.pad("hat 0 0 4", pause=0.12)
            r.pad("hat 0 0 0", pause=0.12)
        self.tap(r, 0)
        time.sleep(0.4)
        self.keep(r, "gamepad_joystick.png")
        for _ in range(4):
            r.pad("hat 0 0 4", pause=0.12)
            r.pad("hat 0 0 0", pause=0.12)
        self.tap(r, 0)
        r.pad("axis 0 3 32767", pause=0.3)
        r.pad("axis 0 3 0", pause=0.4)
        self.assertRegex(self.ini(), r"pad_[0-9a-f]{32}_save_state=axis:3\+\n")
        self.tap(r, 1, 1)
        time.sleep(0.5)
        r.pad("axis 0 3 32767", pause=0.3)
        r.pad("axis 0 3 0", pause=0.3)
        self.assertEqual(self.fired(r, "save_state"), 2)
        self.down(r, 8)
        self.down(r, 9)
        r.p.wait(10)
        self.assertEqual(self.fired(r, "quit"), 1)

    # -- configuration
    def test_config_keys_and_damaged_lines(self):
        self.write("save/romsetbor.ini",
                   "pad_save_state = gc:guide\npad-load-state=MOD+GC:A\npad_quit=none\n"
                   "pad_menu=mod+gc:nonsense\npad_wat=gc:a\npad_modifier=mod+gc:a\n"
                   "pad_screenshot=" + "x" * 300 + "\npad_record=button:999\npad_=\n"
                   "pad_0123_menu=gc:a\n\x01\x02junk\n")
        r = self.start()
        self.assertIn("cannot use 'mod+gc:nonsense'", r.log())
        self.assertIn("unknown gamepad shortcut name 'pad_wat'", r.log())
        self.tap(r, GUIDE)
        self.combo(r, A, hold=1.0)
        self.combo(r, START, hold=2.0)
        self.combo(r, X)
        self.assertEqual([self.fired(r, n) for n in ("save_state", "load_state", "quit", "menu")],
                         [1, 1, 0, 1], r.log()[-3000:])

    def test_old_fast_forward_setting_keeps_working(self):
        self.write("save/romsetbor_controls.ini", "[player1]\nfast_forward=gc:back\n")
        r = self.start()
        self.down(r, BACK)
        time.sleep(0.5)
        self.assertIn('"event":"on"', r.log(), r.log()[-2000:])
        self.up(r, BACK)
        self.combo(r, RB)
        self.assertEqual(self.fired(r, "save_state"), 1)
        r.stop()
        self.write("save/romsetbor_controls.ini", "[player1]\nfast_forward=gc:y\n")
        r = self.start()
        self.combo(r, Y)
        self.assertEqual(self.fired(r, "shader_next"), 1)
        self.assertNotIn('"event":"on"', r.log())
        self.down(r, Y)
        time.sleep(0.5)
        self.assertIn('"event":"on"', r.log().lower().replace("_", "-"))
        self.up(r, Y)

    def test_select_start_with_quick_exit(self):
        r = self.start("--quick-exit")
        self.down(r, BACK)
        self.down(r, START)
        r.p.wait(12)
        self.assertEqual(self.fired(r, "quit"), 1)

    def test_automation_runs_are_untouched(self):
        for args in (["--attract"], ["--netplay"], ["--replay"]):
            r = self.start(*args)
            self.down(r, X)
            self.assertEqual(self.now(r), G_X_BUTTON, args)
            self.down(r, BACK)          # passed on at once, not held back
            time.sleep(0.2)
            self.assertTrue(self.seen(r) & SELECT, str(args) + r.log()[-1500:])
            self.up(r, BACK)            # (Select may back out of the game here)
            self.up(r, X)
            self.assertNotIn("gamepad:", r.log())
            r.stop()


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--shots")
    ARGS, rest = ap.parse_known_args()
    if ARGS.shots:
        ARGS.shots = os.path.abspath(ARGS.shots)
    h.setup(ARGS.exe)
    try:
        unittest.main(argv=[sys.argv[0]] + rest, verbosity=2, warnings="ignore")
    finally:
        h.teardown()
