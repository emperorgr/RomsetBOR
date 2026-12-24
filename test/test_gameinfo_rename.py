#!/usr/bin/env python3
"""--extract-info after a data folder was renamed (standalone/gameinfo_extract.c).

  python3 test/test_gameinfo_rename.py <romsetbor program>

Builds a tiny .pak with a move list in _Data/<game> and checks when the cached
.info.json is kept and when it is built again. See docs/gameinfo.md, Cache.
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
MOVELIST = "Hero:\n\nPower Wave: D F A\n\nJunk Line: F F A\n"


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


class DataFolderRename(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="gir")
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.program = os.path.join(self.dir, os.path.basename(PROGRAM))
        shutil.copy2(PROGRAM, self.program)
        for name, text in FILES.items():
            write(os.path.join(self.dir, "src", name), text)
        self.games = os.path.join(self.dir, "games")
        self.pak = os.path.join(self.games, "synthetic game.pak")
        os.makedirs(self.games)
        subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"),
                        os.path.join(self.dir, "src"), self.pak],
                       check=True, stdout=subprocess.DEVNULL)
        # "Synthetic_Game" is still found for "synthetic game.pak" (only
        # letters and digits are compared), so the game stays matched
        self.folder = "synthetic game"
        write(self.path(self.folder, "movelist.txt"), MOVELIST)

    def path(self, *parts):
        return os.path.join(self.games, "_Data", *parts)

    def rename(self, new):
        os.rename(self.path(self.folder), self.path(new))
        self.folder = new

    def extract(self, *extra):
        """Returns (cached, info)."""
        out = os.path.join(self.dir, "out")
        run = subprocess.run([self.program, "--extract-info", self.pak, "--out", out, *extra],
                             cwd=self.dir, capture_output=True, timeout=60)
        self.assertEqual(run.returncode, 0, run.stderr.decode(errors="replace"))
        summary = json.loads(run.stdout.decode().strip().splitlines()[-1])
        with open(summary["file"], "rb") as f:
            info = json.loads(f.read().decode("utf-8"))
        self.meta_path = os.path.join(out, ".gameinfo_cache", summary["cache_key"] + ".json")
        return summary["cached"], info

    def meta(self):
        with open(self.meta_path, "rb") as f:
            return json.loads(f.read().decode("utf-8"))

    def make_old_meta(self):
        meta = self.meta()
        del meta["data_dirs"]
        write(self.meta_path, json.dumps(meta, separators=(",", ":")) + "\n")

    @staticmethod
    def paths(info):
        found = [x["file"] for x in info["images"] + info["notes"]]
        found += [m["source_file"] for c in info["characters"] for m in c["moves"]]
        return {p for p in found if p.startswith("_Data/")}

    def check(self, cached, folder, *extra):
        was_cached, info = self.extract(*extra)
        self.assertEqual((was_cached, self.paths(info)),
                         (cached, {"_Data/%s/movelist.txt" % folder}))
        return info

    def test_rename_rebuilds_once(self):
        self.check(False, "synthetic game")
        self.check(True, "synthetic game")
        self.rename("Synthetic_Game")
        self.check(False, "Synthetic_Game")
        self.check(True, "Synthetic_Game")

    def test_case_only_rename(self):
        self.check(False, "synthetic game")
        self.rename("Synthetic Game")
        self.check(False, "Synthetic Game")
        self.check(True, "Synthetic Game")

    def test_old_meta_unchanged_folder_stays_cached(self):
        self.check(False, "synthetic game")
        field = self.meta()["data_dirs"]
        self.make_old_meta()
        self.check(True, "synthetic game")
        self.assertEqual(self.meta()["data_dirs"], field)
        self.check(True, "synthetic game")

    def test_old_meta_renamed_folder_rebuilds(self):
        for new in ("Synthetic_Game", "synthetic-GAME"):
            self.extract()
            self.make_old_meta()
            self.rename(new)
            self.check(False, new)
            self.assertIn("data_dirs", self.meta())
            self.check(True, new)

    def test_old_meta_folder_gone(self):
        self.extract()
        self.make_old_meta()
        self.rename("something else")
        cached, info = self.extract()
        self.assertEqual((cached, self.paths(info)), (False, set()))
        self.assertTrue(self.extract()[0])

    def test_old_meta_loose_file_does_not_loop(self):
        write(self.path("synthetic game readme.txt"), "A small made-up game.\n")
        self.extract()
        self.make_old_meta()
        self.assertTrue(self.extract()[0])
        self.assertTrue(self.extract()[0])

    def test_data_dir_switch(self):
        other = os.path.join(self.games, "_Data", "other folder")
        shutil.copytree(self.path(self.folder), other)
        self.check(False, "synthetic game")
        self.check(False, "other folder", "--data-dir", other)
        self.check(True, "other folder", "--data-dir", other)
        self.check(False, "synthetic game")

    def test_reviewed_names_after_rebuild_and_force(self):
        sha = self.extract()[1]["pak_sha256"]
        write(os.path.join(self.dir, "reviewed_names.txt"),
              "G\t%s\tsynth\nD\thero\tJunk Line\tF F A\t\n" % sha)

        def names(info):
            return {m["name"] for c in info["characters"] for m in c["moves"]}

        self.rename("Synthetic_Game")
        info = self.check(False, "Synthetic_Game")
        self.assertIn("Power Wave", names(info))
        self.assertNotIn("Junk Line", names(info))
        info = self.check(False, "Synthetic_Game", "--force")
        self.assertNotIn("Junk Line", names(info))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    PROGRAM = os.path.abspath(sys.argv.pop(1))
    unittest.main()
