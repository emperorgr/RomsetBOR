#!/usr/bin/env python3
"""Tests for the "save states question" (docs/save-question.md).

  python3 test/test_save_question.py                      logic (C, with sanitizers)
  python3 test/test_save_question.py --exe ./romsetbor    ... plus the program
      [--fail-exe <test build>]   ... plus a failing / crashing save-state engine
      [--table-exe <test build>]  ... plus a game in the built-in known-game table
      [--core ./romsetbor_libretro.so]   ... plus the libretro core option
      [--shots <folder>]          keep screenshots

The question only comes up when the best engine has no save states. All 43
engines have them now, so the program tests use a test build in which engine
4456 has none (never released):

  make -f test/nostate.mk ENGINES_EXTRA="4456 6330" TARGET_NAME=romsetbor_nostate
  make -f test/nostate.mk ENGINES_EXTRA="4456 6330" TARGET_NAME=romsetbor_nostate standalone
  python3 test/test_save_question.py --exe ./romsetbor_nostate --core ./romsetbor_nostate_libretro.so

With a normal build, the cases that need the question are reported as skipped.
--table-exe and --fail-exe builds must be made the same way. Linux with Xvfb,
xdotool, Pillow, ffmpeg.
"""
import argparse, struct
import os
import shutil
import signal
import subprocess
import sys
import time
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sq_harness as h  # noqa: E402

ROOT = h.ROOT
ARGS = None
ASKED = "[RomsetBOR] save states question:"
# SDL_GameControllerButton
A, B, BACK, START, UP, DOWN = 0, 1, 4, 6, 11, 12
HAS_STATES = "Save states: "
NO_STATES = "Save states are not available in this run."
PROBED = {}     # program path -> does its engine 4456 lack save states


class Logic(h.Case):
    def test_save_choice_c(self):
        exe = self.path("sct")
        cmd = ["gcc", "-std=gnu99", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
               "-fno-sanitize-recover=all", "-I" + os.path.join(ROOT, "common"), "-o", exe,
               os.path.join(ROOT, "test", "test_save_choice.c"),
               os.path.join(ROOT, "common", "save_choice.c"),
               os.path.join(ROOT, "common", "known_games.c"),
               os.path.join(ROOT, "common", "known_games_table.c")]
        # known_games.c also asks detect.c for per-game settings
        obj = self.path("detect.o")
        subprocess.run(["gcc", "-std=gnu99", "-g", "-c", "-I" + os.path.join(ROOT, "common"),
                        os.path.join(ROOT, "common", "detect.c"), "-o", obj], check=True)
        subprocess.run(cmd + [obj], check=True)
        p = subprocess.run([exe, self.tmp], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)


class Program(h.Case):
    def setUp(self):
        super().setUp()
        if not ARGS.exe:
            self.skipTest("no --exe")

    # -- helpers
    def start(self, game, *args, exe=None, env=None):
        return h.Run(self, ["--save-dir", self.path("save"), "--video-driver", "sdl", *args, game],
                     exe=exe, env=env)

    def need_engine_without_states(self, exe=None):
        """Skips unless engine 4456 of `exe` has no save states. It asks the
        engine (chosen by hand, so the question logic is not involved)."""
        exe = exe or h.Env.exe
        if exe not in PROBED:
            r = h.Run(self, ["--save-dir", self.path("probe"), "--video-driver", "sdl", "--engine", "4456",
                             self.game(folder="probe_game")], exe=exe)
            end = time.time() + 60
            while time.time() < end and r.alive() and HAS_STATES not in r.log() and NO_STATES not in r.log():
                time.sleep(0.05)
            log = r.log()
            r.stop()
            self.assertTrue(HAS_STATES in log or NO_STATES in log, "cannot tell:\n" + log[-3000:])
            PROBED[exe] = NO_STATES in log
        if not PROBED[exe]:
            self.skipTest("engine 4456 has save states in this build, so the question cannot come up "
                          "(use the test/nostate.mk build)")

    def asked(self, r, timeout=60):
        self.need_engine_without_states(r.p.args[0])
        self.assertTrue(r.wait_for(ASKED, timeout), "no question:\n" + r.log()[-3000:])
        time.sleep(0.6)     # input from the launch is ignored for 0.4 s

    def running(self, r, engine):
        """The game is running on `engine`."""
        self.assertTrue(r.wait_for("Engine choice:", 60), r.log()[-3000:])
        self.assertTrue(r.wait_for("Starting engine %s " % engine, 30), r.log()[-3000:])
        time.sleep(1.5)
        self.assertTrue(r.alive(), r.log()[-3000:])

    def silent(self, game, engine, *args, **kw):
        """Starts, must reach `engine` with no question and no input at all."""
        r = self.start(game, *args, **kw)
        self.assertTrue(r.wait_for("Starting engine %s " % engine, 60), r.log()[-3000:])
        self.assertNotIn(ASKED, r.log())
        r.stop()
        return r

    def choices(self):
        return [l.split("\t") for l in self.read("save/save_state_choices.txt").splitlines()
                if l and not l.startswith("#")]

    def answers(self):
        return [c[0].split()[0] for c in self.choices()]

    def engines(self):
        """The engine each stored answer stands for."""
        return [(c[0].split() + [""])[1] for c in self.choices()]

    def keep(self, r, name):
        if ARGS.shots:
            os.makedirs(ARGS.shots, exist_ok=True)
            r.shot(os.path.join(ARGS.shots, name))

    # -- when it asks
    def test_default_is_no_and_remembered(self):
        game = self.game()
        r = self.start(game)
        self.asked(r)
        self.assertIn("yes = 4153, no = 4456", r.log())
        self.keep(r, "question.png")
        time.sleep(3)
        self.assertNotIn("Engine choice", r.log())      # it waits for the user
        r.key("Return")
        self.running(r, "4456")
        r.stop()
        self.assertEqual(self.answers(), ["no"])
        self.assertTrue(self.choices()[0][1].startswith("fp:"))
        self.silent(game, "4456")

    def test_yes_is_remembered_and_survives_rename_and_move(self):
        game = self.game()
        r = self.start(game)
        self.asked(r)
        r.key("Up", "Return")
        self.running(r, "4153")
        self.assertIn("Using 4153. Saves are kept per engine.", r.log())
        self.keep(r, "after_yes.png")
        r.stop()
        self.assertEqual(self.answers(), ["yes"])
        self.silent(game, "4153")
        moved = self.game("Completely other name.pak", folder="elsewhere/x")
        os.remove(game)
        self.silent(moved, "4153")
        self.assertEqual(len(self.choices()), 1)

    def test_shortcut_keys_and_cancel(self):
        game = self.game()
        for key in ("Escape", "BackSpace"):
            r = self.start(game)
            self.asked(r)
            r.key(key)
            self.running(r, "4456")
            r.stop()
            self.assertEqual(self.choices(), [], key)
        r = self.start(game)
        self.asked(r)           # asked again after a cancel
        r.key("y")
        self.running(r, "4153")
        r.stop()
        other = self.game("B.pak", "lib/B", source=self.other_pak())
        r = self.start(other)
        self.asked(r)
        r.key("n")
        self.running(r, "4456")
        r.stop()
        self.assertEqual(sorted(self.answers()), ["no", "yes"])

    def other_pak(self):
        """The same game with a different directory, hence another fingerprint."""
        d = self.path("mod2")
        shutil.copytree(h.Env.moddir, d)
        self.write("mod2/data/extra_note.txt", "another game\n")
        out = self.path("mod2.pak")
        subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), d, out],
                       check=True, capture_output=True)
        return out

    def test_closing_the_window_stops_without_loading(self):
        r = self.start(self.game())
        self.asked(r)
        r.p.send_signal(signal.SIGTERM)     # SDL turns it into SDL_QUIT
        self.assertEqual(r.p.wait(20), 0, r.log()[-2000:])
        self.assertNotIn("Starting engine", r.log())
        self.assertEqual(self.choices(), [])

    def test_engine_with_save_states_is_never_asked(self):
        for build, engine in ((None, None), (4153, "4153"), (7735, "7735")):
            game = self.game(folder="lib/g%s" % build, build=build)
            r = self.start(game)
            self.assertTrue(r.wait_for("Starting engine", 60))
            time.sleep(0.5)
            self.assertNotIn(ASKED, r.log())
            if engine:
                self.assertIn("Starting engine %s " % engine, r.log())
            else:       # no videos: plain 8025 and never 8025_webm
                self.assertNotIn("Starting engine 8025_webm", r.log())
            r.stop()

    def test_game_with_videos_is_offered_the_webm_engine(self):
        d = self.path("webm")
        shutil.copytree(h.Env.moddir, d)
        self.write("webm/data/videos/intro.webm", "not really a video")
        pak = self.path("webm.pak")
        subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), d, pak],
                       check=True, capture_output=True)
        r = self.start(self.game("W.pak", "lib/W", source=pak))
        self.asked(r)
        self.assertIn("yes = 8025_webm, no = 4456", r.log())
        r.key("Escape")

    def test_explicit_choices_are_never_asked(self):
        game = self.game()
        self.silent(game, "4456", "--engine", "4456")
        self.silent(game, "7735", "--engine", "7735")
        cfg = self.write("a.ini", "engine=4456\n")
        self.silent(game, "4456", "--config", cfg)
        self.write("lib/Game/Game.pak.ini", "engine=4456\n")
        self.silent(game, "4456")
        os.remove(game + ".ini")
        self.write("lib/Game/Game.anybor", "[overrides]\nengine=4456\n")
        self.silent(game, "4456")
        os.remove(self.path("lib/Game/Game.anybor"))
        self.silent(self.game("Tagged [ob4456].pak"), "4456")
        r = self.start(self.game("Gone [ob9999].pak"))     # tag not in this build
        self.assertTrue(r.wait_for("Starting engine", 60))
        self.assertNotIn(ASKED, r.log())
        r.stop()
        self.assertEqual(self.choices(), [])

    def test_users_known_games_list_is_an_explicit_choice(self):
        sys.path.insert(0, os.path.join(ROOT, "tools"))
        import gen_known_games as gen
        app = self.path("app", "romsetbor")
        shutil.copy(ARGS.exe, app)
        self.write("app/known_games.txt", "%s 4456 Mine\n" % gen.fingerprint(h.Env.mod))
        r = self.silent(self.game(), "4456", exe=app)
        self.assertIn("(known game)", r.log())

    def test_automation_and_hidden_windows_never_ask(self):
        game = self.game()
        cases = [
            ["--netplay"], ["--attract"], ["--replay"], ["--macro-test"],
            ["--auto-capture", "title"],
            ["--auto-capture", "title,gameplay", "--capture-exit", "--capture-max-seconds", "5"],
            ["--auto-clip", "2"], ["--auto-clip", "2", "--auto-clip-gameplay"],
            ["--gameplay-test", self.path("gp.json"), "--gameplay-seconds", "5", "--gameplay-exit"],
        ]
        # a remembered "yes" and "always" must not change these runs either
        self.seed("yes")
        for args in cases:
            with self.subTest(args=args):
                self.silent(game, "4456", "--save-state-question", "always", *args)
        for var in ("ROMSETBOR_NETPLAY", "ROMSETBOR_ATTRACT", "ROMSETBOR_REPLAY",
                    "ROMSETBOR_STATE_TEST", "ROMSETBOR_FF_TEST"):
            with self.subTest(env=var):
                self.silent(game, "4456", env={var: "1" if "TEST" not in var else "100000:quit"})
        for driver in ("dummy", "offscreen"):
            with self.subTest(driver=driver):
                self.silent(game, "4456", env={"SDL_VIDEODRIVER": driver})
        os.remove(self.path("save/save_state_choices.txt"))
        for driver in ("dummy", "offscreen"):
            self.silent(game, "4456", env={"SDL_VIDEODRIVER": driver})
        self.assertEqual(self.choices(), [])

    def seed(self, answer, game=None):
        """Answers once through the real question."""
        r = self.start(game or self.game())
        self.asked(r)
        r.key("y" if answer == "yes" else "n")
        self.assertTrue(r.wait_for("Starting engine", 60))
        time.sleep(1)
        r.stop()

    def test_detect_build_does_not_ask(self):
        r = h.Run(self, ["--save-dir", self.path("save"), "--detect-build", self.game()])
        self.assertEqual(r.p.wait(60), 0)
        self.assertNotIn(ASKED, r.log())

    def test_studio_launch(self):
        game = self.game()
        for env, args in (({"ROMSET_STUDIO_LAUNCH": "1"}, ["--engine", "4456"]),
                          ({}, ["--studio-launch", "--engine", "4456"])):
            self.silent(game, "4456", *args, env=env)
        r = self.start(game, env={"ROMSET_STUDIO_LAUNCH": "1"})
        self.asked(r)
        r.key("Escape")
        self.running(r, "4456")

    # -- the setting
    def test_setting_never_and_always(self):
        self.need_engine_without_states()
        game = self.game()
        self.silent(game, "4456", "--save-state-question", "never")
        cfg = self.write("never.ini", "save_state_question = NEVER\n")
        self.silent(game, "4456", "--config", cfg)
        self.assertEqual(self.choices(), [])
        self.silent_run_and_wait(game, "4153", "--save-state-question", "always")
        # what "always" picked is remembered like a "yes", so its saves stay visible
        self.assertEqual((self.answers(), self.engines()), (["yes"], ["4153"]))
        self.silent_run_and_wait(game, "4153")
        self.silent_run_and_wait(game, "4153", "--save-state-question", "never")
        self.forget()
        self.write("save/romsetbor.ini", "save-state-question=always\n")
        self.silent_run_and_wait(game, "4153")
        os.remove(self.path("save/romsetbor.ini"))
        self.forget()
        # "always" beats a remembered "no"; the memory is kept for "ask"
        self.seed("no", game)
        self.silent_run_and_wait(game, "4153", "--save-state-question", "always")
        self.assertEqual(self.answers(), ["no"])
        self.silent(game, "4456")
        r = self.start(self.game("C.pak", "lib/C", source=self.other_pak()),
                       "--save-state-question", "sometimes")
        self.asked(r)
        self.assertIn("must be ask, always or never", r.log())

    def silent_run_and_wait(self, game, engine, *args):
        r = self.start(game, *args)
        self.running(r, engine)
        self.assertNotIn(ASKED, r.log())
        r.stop()

    # -- saves
    def test_existing_saves_move_the_default(self):
        game = self.game()
        self.write("save/OpenBOR/4153/Saves/Game.sav", "data")
        r = self.start(game)
        self.asked(r)
        self.keep(r, "question_saves_on_alternative.png")
        r.key("Return")
        self.running(r, "4153")
        r.stop()
        os.remove(self.path("save/save_state_choices.txt"))
        self.write("save/OpenBOR/4456/Saves/Game.hi", "data")
        os.remove(self.path("save/OpenBOR/4153/Saves/Game.sav"))
        for f in os.listdir(self.path("save/OpenBOR/4153/Saves")):
            os.remove(self.path("save/OpenBOR/4153/Saves", f))
        r = self.start(game)
        self.asked(r)
        self.keep(r, "question_saves_on_current.png")
        r.key("Return")
        self.running(r, "4456")
        r.stop()
        r = self.start(game, "--save-state-question", "always")
        os.remove(self.path("save/save_state_choices.txt"))
        r.stop()
        r = self.start(game, "--save-state-question", "always")
        self.running(r, "4153")
        self.assertIn("Older saves stay with engine 4456.", r.log())

    # -- remembered answers against the saved-progress rule (test table build:
    # the mod is a known game for 4456, which has no save states)
    def table_game(self):
        if not ARGS.table_exe:
            self.skipTest("no --table-exe")
        return self.game(folder="lib/K")

    def table_run(self, game, expect, *args, exe=None):
        r = self.start(game, *args, exe=exe or ARGS.table_exe)
        self.assertTrue(r.wait_for("Engine choice: %s" % expect, 60), r.log()[-3000:])
        self.assertNotIn(ASKED, r.log())
        time.sleep(1.5)
        r.stop()
        return r.log()

    def answer_table(self, game, key, engine):
        r = self.start(game, exe=ARGS.table_exe)
        self.asked(r)
        r.key(key)
        self.running(r, engine)
        r.stop()
        return r.log()

    def test_remembered_yes_wins_over_the_progress_rule(self):
        game = self.table_game()
        self.answer_table(game, "y", "4153")
        # the player saves: progress is now "under another engine" than the tested one
        self.write("save/OpenBOR/4153/Saves/Game.sav", "data")
        log = self.table_run(game, "4153 (remembered answer)")
        self.assertNotIn("your saved progress is under engine", log)
        self.table_run(game, "4153 (remembered answer)", "--save-state-question", "never")
        self.table_run(game, "4456 (user: engine option)", "--engine", "4456")
        self.write("lib/K/Game.pak.ini", "engine=7735\n")
        self.table_run(game, "7735")
        os.remove(game + ".ini")
        self.table_run(game, "4153 (remembered answer)")
        self.assertEqual((self.answers(), self.engines()), (["yes"], ["4153"]))

    def test_remembered_no_wins_over_progress_that_appears_later(self):
        game = self.table_game()
        self.answer_table(game, "n", "4456")
        self.assertEqual((self.answers(), self.engines()), (["no"], ["4456"]))
        self.write("save/OpenBOR/7735/Saves/Game.hi", "data")
        log = self.table_run(game, "4456 (remembered answer)")
        self.assertNotIn("your saved progress is under engine", log)

    def test_progress_rule_then_question_offers_the_engine_with_the_saves(self):
        game = self.table_game()
        # an older save under 6391: the table is skipped, detection picks 4456
        self.write("save/OpenBOR/6391/Saves/Game.sav", "data")
        r = self.start(game, exe=ARGS.table_exe)
        self.asked(r)
        self.assertIn("your saved progress is under engine 6391", r.log())
        self.assertIn("yes = 6391, no = 4456", r.log())
        self.keep(r, "question_saves_on_alternative.png")
        r.key("Return")         # default is Yes: it keeps the saves
        self.running(r, "6391")
        r.stop()
        self.assertEqual((self.answers(), self.engines()), (["yes"], ["6391"]))
        self.table_run(game, "6391 (remembered answer)")

    def test_a_save_state_counts_as_progress_in_the_wording(self):
        game = self.table_game()
        head = struct.pack("<II16sQ", 0x31545352, 2, b"4153", 1)
        self.write("save/OpenBOR/4153/Saves/x", "")
        with open(self.path("save/OpenBOR/4153/Saves/state_slot_03.rbst"), "wb") as f:
            f.write(head + struct.pack("<Q", os.path.getsize(game)) + bytes(16))
        r = self.start(game, exe=ARGS.table_exe)
        self.asked(r)
        r.key("Return")
        self.running(r, "4153")

    def test_remembered_answer_beats_a_known_games_list(self):
        game = self.table_game()
        self.answer_table(game, "y", "4153")
        sys.path.insert(0, os.path.join(ROOT, "tools"))
        import gen_known_games as gen
        # the list sits next to the program
        exe = self.path("app", "romsetbor")
        shutil.copy(ARGS.table_exe, exe)
        self.write("app/known_games.txt", "%s 7735 Listed\n" % gen.fingerprint(game))
        self.table_run(game, "4153 (remembered answer)", exe=exe)
        self.assertEqual(self.answers(), ["yes"])

    def test_remembered_engine_that_stops_loading(self):
        if not ARGS.fail_exe:
            self.skipTest("no --fail-exe")
        for key, engine, other in (("y", "4153", "4456"), ("n", "4456", None)):
            with self.subTest(key=key):
                self.forget()
                game = self.game()
                self.seed("yes" if key == "y" else "no", game)
                r = self.start(game, exe=ARGS.fail_exe, env={"SQTEST_FAIL": engine})
                self.assertTrue(r.wait_for("remembered engine could not load", 60), r.log()[-3000:])
                if other:
                    self.running(r, other)
                else:
                    time.sleep(3)
                self.assertNotIn(ASKED, r.log())
                r.stop()
                self.assertEqual((self.answers(), self.engines()), (["failed"], [engine]))
                self.silent(game, "4456", exe=ARGS.fail_exe)

    # -- names and keys
    def test_non_english_names(self):
        game = self.game("\u30b2\u30fc\u30e0 \u00dc.pak", "\u0391\u03c1\u03c7\u03b5\u03af\u03b1/g")
        r = self.start(game)
        self.asked(r)
        self.keep(r, "question_japanese_name.png")
        r.key("y")
        self.running(r, "4153")
        r.stop()
        self.silent_run_and_wait(game, "4153")

    def test_folder_game_uses_the_path(self):
        d = self.path("\u03a0\u03b1\u03b9\u03c7\u03bd\u03af\u03b4\u03b9 one")
        shutil.copytree(h.Env.moddir, d)
        self.write(os.path.basename(d) + "/Logs/OpenBorLog.txt", "OpenBoR v3.0 Build 4456\n")
        r = self.start(d)
        self.asked(r)
        r.key("y")
        self.assertTrue(r.wait_for("Starting engine 4153 ", 60), r.log()[-2000:])
        time.sleep(1.5)
        r.stop()
        (answer, key), = self.choices()
        self.assertEqual((answer.split()[0], key), ("yes", "path:" + os.path.realpath(d)))
        self.silent_run_and_wait(os.path.basename(d) + "/", "4153")    # relative, trailing slash

    def test_zip(self):
        self.game()
        z = self.path("lib/Game/g.zip")
        with zipfile.ZipFile(z, "w") as f:
            f.write(h.Env.mod, "inside.pak")
        r = self.start(z)
        self.asked(r)
        r.key("y")
        self.running(r, "4153")
        r.stop()
        self.assertTrue(self.choices()[0][1].startswith("fp:"))
        self.silent_run_and_wait(z, "4153")

    # -- damage
    def test_damaged_choices_file(self):
        game = self.game()
        junk = (b"\x00\xff" * 4000 + b"\nyes\nyes\t\nmaybe\tfp:00\nyes\tnot-a-key\n" + b"x" * 20000 +
                b"\n" + bytes(range(256)) * 8 + b"\nno 4456\tpath:/kept/entry\nyes 4153\tfp:trunc")
        open(self.path("save/save_state_choices.txt"), "wb").write(junk)
        r = self.start(game)
        self.asked(r)
        r.key("n")
        self.running(r, "4456")
        r.stop()
        self.assertEqual(sorted(self.answers()), ["no", "no", "yes"])
        self.silent(game, "4456")
        os.remove(self.path("save/save_state_choices.txt"))
        os.makedirs(self.path("save/save_state_choices.txt"))     # a folder in the way
        r = self.start(game)
        self.asked(r)
        r.key("y")
        self.running(r, "4153")

    # -- pads
    def pad_start(self, game, kind="gc"):
        r = self.start(game)
        self.asked(r)
        r.pad("attach 0 " + kind, pause=0.8)     # hot-plugged while the question is up
        return r

    def forget(self):
        try:
            os.remove(self.path("save/save_state_choices.txt"))
        except FileNotFoundError:
            pass

    def test_game_controller(self):
        game = self.game()
        for steps, engine, stored in (
                ([UP, A], "4153", ["yes"]),
                ([A], "4456", ["no"]),
                ([DOWN, UP, START], "4153", ["yes"]),
                ([B], "4456", []),
                ([BACK], "4456", [])):
            with self.subTest(steps=steps):
                self.forget()
                r = self.pad_start(game)
                for b in steps:
                    r.tap(b)
                self.running(r, engine)
                r.stop()
                self.assertEqual(self.answers(), stored)
        self.forget()
        r = self.pad_start(game)
        r.pad("axis 0 1 -32000")
        r.pad("axis 0 1 0")
        r.tap(A)
        self.running(r, "4153")

    def test_unknown_joystick(self):
        game = self.game()
        for steps, engine, stored in (
                (["hat 0 0 1", "hat 0 0 0", "btn 0 0 1", "btn 0 0 0"], "4153", ["yes"]),
                (["axis 0 0 -32000", "axis 0 0 0", "btn 0 0 1", "btn 0 0 0"], "4153", ["yes"]),
                (["btn 0 0 1", "btn 0 0 0"], "4456", ["no"]),
                (["btn 0 1 1", "btn 0 1 0"], "4456", [])):
            with self.subTest(steps=steps):
                self.forget()
                r = self.pad_start(game, "joy")
                for s in steps:
                    r.pad(s)
                self.running(r, engine)
                r.stop()
                self.assertEqual(self.answers(), stored)

    def test_button_already_held_does_not_answer(self):
        self.need_engine_without_states()
        r = self.start(self.game(), env={})
        self.assertTrue(r.wait_for(ASKED, 60))
        r.pad("attach 0 gc", "btn 0 0 1", pause=0.0)    # within the first 0.4 s
        time.sleep(2)
        self.assertNotIn("Engine choice", r.log())

    # -- F1 menu
    def test_f1_entries(self):
        game = self.game()
        self.seed("no", game)
        r = self.start(game)
        self.running(r, "4456")
        time.sleep(1)
        r.key("F1", pause=0.5)
        r.key(*["Down"] * 6)
        self.keep(r, "f1_options.png")
        r.key("Return", pause=0.5)
        self.assertEqual(self.read("save/romsetbor.ini"), "save_state_question=always\n")
        self.keep(r, "f1_options_always.png")
        r.key("Right", pause=0.4)
        self.assertEqual(self.read("save/romsetbor.ini"), "save_state_question=never\n")
        r.key("Right", pause=0.4)
        self.assertEqual(self.read("save/romsetbor.ini"), "save_state_question=ask\n")
        r.key("Left", pause=0.4)
        self.assertEqual(self.read("save/romsetbor.ini"), "save_state_question=never\n")
        self.assertEqual(self.answers(), ["no"])
        r.key("Down", "Return", pause=0.5)
        self.assertEqual(self.choices(), [])
        self.keep(r, "f1_options_reset.png")
        r.stop()
        self.silent(game, "4456")               # "never" came from the config file
        self.write("save/romsetbor.ini", "# mine\nscale=2\nsave-state-question = never\nskip_intro=off\n")
        r = self.start(game)
        self.running(r, "4456")
        time.sleep(1)
        r.key("F1", pause=0.5)
        r.key(*["Down"] * 6)
        r.key("Right", pause=0.5)
        self.assertEqual(self.read("save/romsetbor.ini"),
                         "# mine\nscale=2\nsave_state_question=ask\nskip_intro=off\n")
        r.stop()
        r = self.start(game)
        self.asked(r)           # reset forgot the "no"

    def test_opengl_window(self):
        r = h.Run(self, ["--save-dir", self.path("save"), self.game()])
        self.asked(r)
        self.keep(r, "question_opengl.png")
        r.key("y")
        self.running(r, "4153")
        self.keep(r, "after_yes_opengl.png")

    # -- the alternative fails (test build: SQTEST_FAIL / SQTEST_ABORT name an engine)
    def test_failing_engine_falls_back_once(self):
        if not ARGS.fail_exe:
            self.skipTest("no --fail-exe")
        game = self.game()
        r = self.start(game, exe=ARGS.fail_exe, env={"SQTEST_FAIL": "4153"})
        self.asked(r)
        r.key("y")
        self.running(r, "4456")
        self.assertEqual(r.log().count(ASKED), 1)
        self.assertEqual(r.log().count("could not load the game: test failure"), 1)
        r.stop()
        self.assertEqual(self.answers(), ["failed"])
        r = self.start(game, exe=ARGS.fail_exe, env={"SQTEST_FAIL": "4153"})
        self.running(r, "4456")
        self.assertNotIn(ASKED, r.log())
        self.assertNotIn("Starting engine 4153", r.log())
        r.stop()
        self.silent(game, "4456", "--save-state-question", "always", exe=ARGS.fail_exe)

    def test_crashing_engine_is_not_tried_again(self):
        if not ARGS.fail_exe:
            self.skipTest("no --fail-exe")
        game = self.game()
        for mode in ([], ["--save-state-question", "always"]):
            self.forget()
            r = self.start(game, *mode, exe=ARGS.fail_exe, env={"SQTEST_ABORT": "4153"})
            if not mode:
                self.asked(r)
                r.key("y")
            r.p.wait(60)
            self.assertEqual(self.answers(), ["pending"])
            r = self.start(game, *mode, exe=ARGS.fail_exe, env={"SQTEST_ABORT": "4153"})
            self.running(r, "4456")
            self.assertNotIn(ASKED, r.log())
            r.stop()
            self.assertEqual(self.answers(), ["failed"])

    def test_both_engines_fail_and_the_program_ends(self):
        # a pak holding only a model list that names a missing file
        sys.path.insert(0, os.path.join(ROOT, "test"))
        from test_known_games import make_pak
        pak = make_pak(self.path("bad.pak"), [("data/models.txt", b"know x data/missing.txt\n")])
        game = self.game("Bad.pak", "lib/Bad", source=pak)
        r = self.start(game)
        self.asked(r)
        r.key("y")
        try:
            r.p.wait(90)
        except subprocess.TimeoutExpired:
            self.fail("did not end:\n" + r.log()[-3000:])
        self.assertEqual(r.log().count(ASKED), 1)
        self.assertIn("could not load", r.log())
        self.assertEqual(self.answers(), ["failed"])

    # -- the built-in known-game table (test build whose table lists the mod for 4456)
    def test_known_game_in_the_built_in_table(self):
        if not ARGS.table_exe:
            self.skipTest("no --table-exe")
        game = self.game(build=None, folder="lib/T")
        r = self.start(game, exe=ARGS.table_exe)
        self.asked(r)
        self.assertIn("no = 4456", r.log())
        r.key("y")
        self.assertTrue(r.wait_for("(save states)", 60), r.log()[-2000:])
        time.sleep(1.5)
        r.stop()
        self.forget()
        r = self.start(game, exe=ARGS.table_exe)
        self.asked(r)
        r.key("n")
        self.assertTrue(r.wait_for("Engine choice: 4456 (known game)", 60))


class Core(h.Case):
    """libretro: no question, only the core option."""
    def test_core_option(self):
        if not ARGS.core:
            self.skipTest("no --core")
        front = self.path("frontend")
        subprocess.run(["gcc", "-O1", "-I" + os.path.join(ROOT, "deps", "libretro-common", "include"),
                        "-o", front, os.path.join(ROOT, "test", "frontend.c"), "-ldl", "-lm"], check=True)
        game = self.game()

        def run(name, **env):
            work = self.path(name)
            os.makedirs(work)
            p = subprocess.run([front, os.path.abspath(ARGS.core), game, work, "60"],
                               capture_output=True, text=True, timeout=180, env=dict(os.environ, **env))
            log = p.stdout + p.stderr
            self.assertNotIn(ASKED, log)
            return log

        self.assertIn("Engine choice: 4456 (detected)", run("a"))
        self.assertIn("Engine choice: 4456 (detected)", run("b", OPENBOR_PREFER_SAVE_STATES="disabled"))
        log = run("c", OPENBOR_PREFER_SAVE_STATES="enabled")
        first = run("probe", OPENBOR_ENGINE="4456")
        self.assertTrue(HAS_STATES in first or NO_STATES in first, first[-3000:])
        if NO_STATES in first:
            self.assertIn("Engine choice: 4153 (save states)", log)
        else:       # 4456 has save states itself: the option changes nothing
            self.assertIn("Engine choice: 4456 (detected)", log)
        self.assertIn("Engine choice: 4456 (user: engine option)",
                      run("d", OPENBOR_PREFER_SAVE_STATES="enabled", OPENBOR_ENGINE="4456"))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    for opt in ("--exe", "--fail-exe", "--table-exe", "--core", "--shots"):
        ap.add_argument(opt)
    ARGS, rest = ap.parse_known_args()
    for name in ("fail_exe", "table_exe", "shots"):
        if getattr(ARGS, name):
            setattr(ARGS, name, os.path.abspath(getattr(ARGS, name)))
    if ARGS.exe:
        h.setup(ARGS.exe)
    try:
        unittest.main(argv=[sys.argv[0]] + rest, verbosity=2, warnings="ignore")
    finally:
        h.teardown()
