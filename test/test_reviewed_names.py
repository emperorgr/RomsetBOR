#!/usr/bin/env python3
"""Reviewed move names survive --extract-info (standalone/gameinfo_reviewed.c).

  python3 test/test_reviewed_names.py <romsetbor program>

Builds a tiny .pak with a move list next to it and runs the extractor with and
without a reviewed_names.txt. See docs/reviewed-names.md.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = None

FILES = {
    "data/models.txt": "load hero data/chars/hero/hero.txt\n",
    "data/chars/hero/hero.txt": "name Hero\ntype player\ncom d f a freespecial\n",
}
MOVELIST = "Hero:\n\nPower Wave: D F A\n\nSky Kik: U U A\n\nJunk Line: F F A\n"


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


class ReviewedNames(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="rvn")
        self.addCleanup(shutil.rmtree, self.dir, True)
        # the user file is looked up next to the program on Windows and in
        # the current folder elsewhere: keep both in the temporary folder
        self.program = os.path.join(self.dir, os.path.basename(PROGRAM))
        shutil.copy2(PROGRAM, self.program)
        for name, text in FILES.items():
            write(os.path.join(self.dir, "src", name), text)
        self.pak = os.path.join(self.dir, "games", "synth.pak")
        os.makedirs(os.path.dirname(self.pak))
        subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"),
                        os.path.join(self.dir, "src"), self.pak],
                       check=True, stdout=subprocess.DEVNULL)
        write(os.path.join(self.dir, "games", "_Data", "synth", "movelist.txt"), MOVELIST)
        self.user = os.path.join(self.dir, "reviewed_names.txt")

    def extract(self, out="out", force=True):
        args = [self.program, "--extract-info", self.pak, "--out", os.path.join(self.dir, out)]
        if force:
            args.append("--force")
        run = subprocess.run(args, cwd=self.dir, capture_output=True, timeout=60)
        self.assertEqual(run.returncode, 0, run.stderr.decode(errors="replace"))
        folder = os.path.join(self.dir, out)
        names = [n for n in os.listdir(folder) if n.endswith(".info.json")]
        self.assertEqual(len(names), 1)
        self.info_path = os.path.join(folder, names[0])
        with open(self.info_path, "rb") as f:
            data = json.loads(f.read().decode("utf-8"))
        data.pop("generated")
        return data

    @staticmethod
    def moves(data):
        return {(c["id"], m["name"]): m for c in data["characters"] for m in c["moves"]}

    def rules(self, data):
        sha = data["pak_sha256"]
        return "\n".join([
            "# test",
            "G\t%s\tsynth" % sha,
            "S\thero\tPower Wave\tD F A\t\thero\tHero\t\tPower Wave\tD F A\ttxt\tx.txt\t0.45",
            "S\thero\tSky Kik\tU U A\t\thero\tHero\t\tSky Kick\tD U A\ttxt\tx.txt\t0.45",
            "D\thero\tJunk Line\tF F A\t",
            "A\tgeneral\tGeneral\t\tThrow\tB+A\timage\thowto.png\t0.40\t",
        ]) + "\n"

    def test_without_rules_two_runs_give_the_same_file(self):
        first = self.extract()
        self.assertEqual(first, self.extract())
        self.assertIn(("hero", "Junk Line"), self.moves(first))

    def test_rules_are_applied_on_every_build(self):
        plain = self.extract()
        write(self.user, self.rules(plain))
        first = self.extract()
        self.assertEqual(first, self.extract())
        moves = self.moves(first)
        self.assertNotIn(("hero", "Junk Line"), moves)
        self.assertNotIn(("hero", "Sky Kik"), moves)
        kick = moves[("hero", "Sky Kick")]
        self.assertEqual((kick["input"], kick["input_display"], kick["needs_check"]),
                         ("D U A", "\u2193\u2191A", False))
        self.assertFalse(moves[("hero", "Power Wave")]["needs_check"])
        self.assertEqual(moves[("general", "Throw")]["input_display"], "\u2190+A")

    def test_cached_file_gets_new_rules_once(self):
        plain = self.extract()
        write(self.user, self.rules(plain))
        cached = self.extract(force=False)
        self.assertIn(("hero", "Sky Kick"), self.moves(cached))
        self.assertEqual(cached, self.extract("fresh"))
        self.extract(force=False)
        stamp = os.stat(self.info_path).st_mtime_ns
        self.extract(force=False)
        self.assertEqual(os.stat(self.info_path).st_mtime_ns, stamp)

    def test_other_games_and_bad_lines_change_nothing(self):
        plain = self.extract()
        sha = plain["pak_sha256"]
        rules = self.rules(plain).replace(sha, "0" * 64)
        bad = ["G\t%s" % sha, "S\thero", "A\tx", "D", "Q\ta\tb",
               "A\t" + "c" * 5000, "A\thero\tHero\t\t" + "n" * 300 + "\tA\ttxt\tf\t0.4\t",
               "A\thero\tHero\t\tBad\tA\ttxt\tf\tnan\t", "A\thero\tHero\t\tBad\x01\tA\ttxt\tf\t0.4\t",
               "D\t" + "\t" * 40]
        with open(self.user, "wb") as f:
            f.write((rules + "\n".join(bad) + "\n").encode() +
                    b"A\thero\tHero\t\t\xff\xfe\tA\ttxt\tf\t0.4\t\n\0\0\nG\t")
        self.assertEqual(plain, self.extract())


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    PROGRAM = os.path.abspath(sys.argv.pop(1))
    unittest.main()
