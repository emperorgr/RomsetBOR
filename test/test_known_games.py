#!/usr/bin/env python3
"""Tests for the known-game table (docs/known-games.md).

  python3 test/test_known_games.py                      lookup + generator tests
  python3 test/test_known_games.py --exe ./romsetbor    ... plus the program
  python3 test/test_known_games.py --core ./romsetbor_libretro.so
                                                        ... plus the libretro core
Needs gcc (CC). The --exe/--core tests also need Pillow and ffmpeg (to make a
small playable test mod) and a Linux or macOS host.
"""
import argparse
import hashlib
import json
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "tools", "gen_known_games.py")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import gen_known_games as gen  # noqa: E402

ARGS = None


def write_text(path, text):
    with open(path, "w") as f:
        f.write(text)


def read_text(path):
    with open(path, errors="replace") as f:
        return f.read()


def make_pak(path, files, magic=b"PACK", offset=None):
    """files: list of (name, bytes). offset: override the directory offset."""
    body, table = bytearray(magic + b"\0\0\0\0"), bytearray()
    for name, data in files:
        raw = name.encode() + b"\0"
        table += struct.pack("<III", 12 + len(raw), len(body), len(data)) + raw
        body += data
    start = len(body)
    body += table + struct.pack("<I", start if offset is None else offset)
    with open(path, "wb") as f:
        f.write(body)
    return path


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def record(path, engine, gameplay, name=None):
    return {"name": name or os.path.basename(path), "sha256": sha(path),
            "result": {"tag": "Working", "engine": engine, "gameplay": gameplay}}


FIGHT = {"real_fight": True, "time_to_first_fight_ms": 4200, "reached_gameplay": True}
NO_FIGHT = {"real_fight": False, "time_to_first_fight_ms": -1, "reached_gameplay": True}
OLD = {"tag": "Gameplay OK", "reached_gameplay": True, "load_ok": True}

FILES = [("data/models.txt", b"know ninja data/chars/a.txt\n"), ("data/a.gif", b"GIF89a" + bytes(50))]


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="kg_")
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def path(self, *p):
        full = os.path.join(self.tmp, *p)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        return full

    def pak(self, name="game.pak", files=FILES, **kw):
        return make_pak(self.path(name), files, **kw)

    def generate(self, records, paks_dir, *extra):
        db = self.path("results.json")
        with open(db, "w", encoding="utf-8-sig") as f:
            json.dump({"records": {r["sha256"] + ":" + r["name"]: r for r in records}}, f)
        c, txt = self.path("out", "table.c"), self.path("out", "list.txt")
        p = subprocess.run([sys.executable, GEN, db, "--paks", paks_dir, "--out-c", c, "--out-txt", txt, *extra],
                           capture_output=True, text=True)
        return p, c, txt


def compile_harness(out_dir, table_c, name="kgt"):
    exe = os.path.join(out_dir, name)
    cmd = [os.environ.get("CC", "gcc"), "-std=gnu99", "-g", "-Wall", "-Wextra", "-Werror",
           "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
           "-I" + os.path.join(ROOT, "common"), "-o", exe,
           os.path.join(ROOT, "test", "test_known_games.c"),
           os.path.join(out_dir, "known_games.o"), os.path.join(out_dir, "detect.o"), table_c]
    subprocess.run(cmd, check=True)
    return exe


class Lookup(Base):
    """common/known_games.c under AddressSanitizer + UBSan."""
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.mkdtemp(prefix="kgb_")
        cc = os.environ.get("CC", "gcc")
        flags = ["-std=gnu99", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                 "-I" + os.path.join(ROOT, "common"), "-c"]
        subprocess.run([cc, *flags, "-Wall", "-Wextra", "-Werror", os.path.join(ROOT, "common", "known_games.c"),
                        "-o", os.path.join(cls.build, "known_games.o")], check=True)
        subprocess.run([cc, *flags, os.path.join(ROOT, "common", "detect.c"),
                        "-o", os.path.join(cls.build, "detect.o")], check=True)
        cls.empty = compile_harness(cls.build, os.path.join(ROOT, "common", "known_games_table.c"), "kgt_committed")

        # an end-to-end table: paks -> generator -> C file -> compiled lookup
        src = os.path.join(cls.build, "paks")
        os.makedirs(src)
        cls.paks = []
        for i in range(40):
            p = make_pak(os.path.join(src, "g%02d.pak" % i), [("data/%d.txt" % i, b"x" * (i + 1))])
            cls.paks.append((p, ["3711", "4153", "6391", "8025_webm"][i % 4]))
        t = Base()
        t.tmp = cls.build
        names = {0: 'Quote " marks ??= (x) [y].pak', 1: "\u00c9toil\u00e9 \u30b2\u30fc\u30e0.pak"}
        p, c, _ = t.generate([record(p, e, FIGHT, names.get(i)) for i, (p, e) in enumerate(cls.paks)], src)
        assert p.returncode == 0, p.stdout + p.stderr
        cls.kgt = compile_harness(cls.build, c)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.build, True)

    def run_kgt(self, *args, exe=None):
        p = subprocess.run([exe or self.kgt, *args], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertNotIn("runtime error", p.stderr)
        return p.stdout.strip()

    def find(self, pak, lst="-", *extra):
        return self.run_kgt("find", pak, lst, *extra)

    def copy_of(self, i=0, name="renamed to something else.PAK"):
        p = self.path(name)
        shutil.copy(self.paks[i][0], p)
        return p

    def test_committed_placeholder_table_matches_nothing(self):
        # The committed table is generated (477 entries), not an empty placeholder.
        # Its entries must be sorted; the temporary test paks are not in it.
        self.assertEqual(self.run_kgt("sorted", exe=self.empty), "477")
        self.assertEqual(self.run_kgt("find", self.paks[0][0], "-", exe=self.empty), "none")

    def test_table_is_sorted_and_every_game_is_found(self):
        self.assertEqual(self.run_kgt("sorted"), "40")
        for p, engine in self.paks:
            self.assertTrue(self.find(p).startswith("match %s builtin" % engine), p)

    def test_c_and_python_fingerprints_agree(self):
        rnd = random.Random(1)
        # directory sizes around the SHA-256 block and the 16 KiB read buffer
        for n in list(range(1, 80)) + [16300, 16384, 16400, 70000]:
            p = self.pak("s.pak", [("n" * min(n, 200), b"")] if n < 200 else
                         [("f%06d" % i, bytes([rnd.randrange(256)])) for i in range(n // 20)])
            self.assertEqual(self.run_kgt("fp", p), gen.fingerprint(p), n)

    def test_renamed_copy_matches(self):
        self.assertTrue(self.find(self.copy_of(0)).startswith("match 3711 builtin Quote \" marks ??="))
        self.assertIn("Etoile ??", self.find(self.paks[1][0]))

    def test_changed_directory_entry_does_not_match(self):
        p = self.copy_of(5)
        data = bytearray(open(p, "rb").read())
        data[-6] ^= 1                                   # last byte of the entry name
        open(p, "wb").write(data)
        self.assertEqual(self.find(p), "none")

    def test_stated_limit_same_size_and_directory_still_matches(self):
        p = self.copy_of(5)
        data = bytearray(open(p, "rb").read())
        data[8] ^= 1                                    # file content, not directory
        open(p, "wb").write(data)
        self.assertTrue(self.find(p).startswith("match"))

    def test_changed_size_does_not_match(self):
        p = self.copy_of(5)
        data = open(p, "rb").read()
        d = struct.unpack("<I", data[-4:])[0]
        open(p, "wb").write(data[:d] + b"\0" + data[d:-4] + struct.pack("<I", d + 1))
        self.assertEqual(self.find(p), "none")

    def test_truncated_garbage_and_empty_files(self):
        good = open(self.paks[3][0], "rb").read()
        cases = {"empty": b"", "3bytes": b"PAC", "header": b"PACK\0\0\0\0", "twelve": b"PACK\0\0\0\0\x08\0\0\0",
                 "truncated": good[:-7], "half": good[:len(good) // 2],
                 "version": b"PACK\1\0\0\0" + good[8:], "text": b"hello world, not a pak"}
        for off in (0, 7, len(good) - 4, len(good) - 3, len(good), 0x7FFFFFFF, 0xFFFFFFFF):
            cases["off%d" % off] = good[:-4] + struct.pack("<I", off)
        for name, data in cases.items():
            p = self.path(name + ".pak")
            open(p, "wb").write(data)
            self.assertEqual(self.find(p), "none", name)
            if name not in ("truncated", "half"):
                self.assertEqual(self.run_kgt("fp", p), gen.fingerprint(p) or "-", name)
        rnd = random.Random(7)
        for i in range(300):
            p = self.path("fuzz.pak")
            body = bytes(rnd.randrange(256) for _ in range(rnd.randrange(0, 80)))
            data = b"PACK\0\0\0\0" + body + struct.pack("<I", rnd.randrange(0, 100))
            open(p, "wb").write(data)
            self.assertEqual(self.run_kgt("fp", p), gen.fingerprint(p) or "-", data)

    def sparse(self, size, directory, entry):
        p = self.path("big.pak")
        with open(p, "wb") as f:
            f.write(b"PACK\0\0\0\0")
            f.seek(directory)
            f.write(entry)
            f.seek(size - 4)
            f.write(struct.pack("<I", directory))
        return p

    def test_sparse_over_4gb(self):
        size = (1 << 32) + 100
        entry = struct.pack("<III", 18, 8, 0) + b"abcde\0"
        # directory just below 4 GiB, file just above: needs 64-bit offsets
        p = self.sparse(size, size - 4 - 200, entry)
        t = time.time()
        fp = self.run_kgt("fp", p)
        self.assertLess(time.time() - t, 5)
        self.assertEqual(fp, gen.fingerprint(p))
        table = open(p, "rb")
        table.seek(size - 204)
        expect = hashlib.sha256(b"RBKG1\n" + struct.pack("<Q", size) + table.read(200)).hexdigest()
        table.close()
        self.assertEqual(fp, expect)

    def test_huge_directory_is_refused(self):
        p = self.sparse((1 << 32) + 100, 8, b"")        # "directory" of 4 GiB
        self.assertEqual(self.run_kgt("fp", p), "-")
        self.assertIsNone(gen.fingerprint(p))

    def test_alternative_magic_folder_and_zip(self):
        for magic in (b"\x1d\x11\x14\x7f", b"SPAK", b"XXXX"):
            p = self.pak("alt.pak", magic=magic)
            self.assertEqual(self.find(p), "none")
            self.assertEqual(self.run_kgt("fp", p), "-")
        self.assertEqual(self.find(self.tmp), "none")
        z = self.path("game.zip")
        import zipfile
        with zipfile.ZipFile(z, "w") as f:
            f.write(self.paks[0][0], "game.pak")
        self.assertEqual(self.find(z), "none")
        self.assertEqual(self.find(self.path("missing.pak")), "none")

    def test_disabled(self):
        self.assertEqual(self.find(self.paks[0][0], "-", "off"), "none")

    def test_list_that_disagrees_with_built_in_is_reported(self):
        lst = self.path("known_games.txt")
        write_text(lst, "%s 7555 T\n" % gen.fingerprint(self.paks[0][0]))
        self.assertEqual(self.find(self.paks[0][0], lst), "match 7555 file T [built-in 3711]")
        write_text(lst, "%s 3711 T\n" % gen.fingerprint(self.paks[0][0]))
        self.assertEqual(self.find(self.paks[0][0], lst), "match 3711 file T")

    def test_pak_ini_and_anybor_override(self):
        for suffix, name, text in ((".pak.ini", "a.pak.ini", "engine=7555\n"),
                                   (".anybor", "a.anybor", "[overrides]\nengine=7555\n")):
            p = self.copy_of(2, "a.pak")
            write_text(self.path(name), text)
            self.assertTrue(self.find(p).startswith("overridden 6391"), suffix)
            os.remove(self.path(name))
        write_text(self.path("a.pak.ini"), "repair=0\n")      # no engine: table applies
        self.assertTrue(self.find(p).startswith("match 6391"))

    def test_external_file(self):
        known, other = self.paks[0][0], self.pak("new.pak", [("data/new", b"abc")])
        fk, fo = gen.fingerprint(known), gen.fingerprint(other)
        lst = self.path("known_games.txt")

        def write(data):
            open(lst, "wb").write(data)

        write(("# comment\r\n\r\n%s 7735 My new game\r\n%s 6391 Overridden title\r\n" % (fo, fk)).encode())
        self.assertEqual(self.find(other, lst), "match 7735 file My new game")
        self.assertEqual(self.find(known, lst), "match 6391 file Overridden title [built-in 3711]")
        write(b"\xef\xbb\xbf" + ("  %s\t8025_WEBM" % fo.upper()).encode())  # BOM, tab, no newline
        self.assertEqual(self.find(other, lst), "match 8025_webm file")
        write(("%s none\n" % fk).encode())
        self.assertEqual(self.find(known, lst), "none")
        write(("%s 4153 first\n%s 7555 last wins\n" % (fo, fo)).encode())
        self.assertEqual(self.find(other, lst), "match 7555 file last wins")
        write(("%s 4153 caf\u00e9 \"q\"\n" % fo).encode("utf-8"))
        self.assertEqual(self.find(other, lst), 'match 4153 file caf?? "q"')
        bad = ["garbage", fo[:-1] + " 4153", fo + "0 4153", fo, fo + " ", fo + " ../../x", fo + " 41-53",
               fo + " " + "9" * 40, fo + "4153", "zz" + fo[2:] + " 4153", "# " + fo + " 4153",
               "x" * 5000, fo + " 4153 " + "long " * 300, "y" * 511 + fo + " 4153"]
        write(("\n".join(bad) + "\n").encode() + bytes(range(256)) * 20)
        self.assertEqual(self.find(other, lst), "none")
        self.assertTrue(self.find(known, lst).startswith("match 3711 builtin"))
        write(("\n".join(bad) + "\n%s 4153 after the junk\n" % fo).encode())
        self.assertEqual(self.find(other, lst), "match 4153 file after the junk")
        write(("%s 4153\n" % fo).encode("utf-16"))       # PowerShell's ">" default
        self.assertEqual(self.find(other, lst), "none")
        self.assertEqual(self.find(other, self.path("nope.txt")), "none")
        self.assertEqual(self.find(other, self.tmp), "none")


class Generator(Base):
    def test_run_files_veto_a_wrong_database_engine(self):
        a, b, c = self.mk("a.pak"), self.mk("b.pak"), self.mk("c.pak")
        recs = [record(p, "4153", FIGHT) for p in (a, b, c)]
        runs = self.path("runs", "x")[:-2]
        row = lambda p, engine, fight: {"pak": "S:\\lib\\" + os.path.basename(p).upper(),
                                        "engine": engine, "gameplay": {"real_fight": fight}}
        for part, rows in (("sweep", [row(a, "4153", False), row(b, "4153", True)]),
                           ("recheck", [dict(row(a, "4153", False),
                                             long_run={"engine": "4153", "gameplay": NO_FIGHT},
                                             other_engine_runs=[{"engine": "3711", "gameplay": FIGHT}])])):
            os.makedirs(os.path.join(runs, part))
            write_text(os.path.join(runs, part, "results.json"), json.dumps(rows))
        r, _, txt = self.generate(recs, self.paks, "--realfight", runs)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        # a: fight seen on another engine only; b: agrees; c: not in the run files
        self.assertEqual(self.entries(txt), {gen.fingerprint(b): "4153", gen.fingerprint(c): "4153"}, r.stdout)
        self.assertIn("VETOED", r.stdout)
        self.assertIn("saw a fight on 3711", r.stdout)
        r, _, _ = self.generate(recs, self.paks, "--realfight", self.path("nowhere"))
        self.assertNotEqual(r.returncode, 0)

    def test_c_string_escaping(self):
        self.assertEqual(gen.c_string('a"b\\c??=\n'), '"a\\"b\\\\c\\?\\?=?"')

    def setUp(self):
        super().setUp()
        self.paks = self.path("paks", "x")[:-2]

    def mk(self, name, tag=None, files=None):
        os.makedirs(os.path.join(self.paks, os.path.dirname(name)), exist_ok=True)
        return make_pak(os.path.join(self.paks, name), files or [("data/" + (tag or name), b"1234")])

    def entries(self, txt):
        return {line.split()[0]: line.split()[1] for line in open(txt) if not line.startswith("#")}

    def test_match_by_content_not_name(self):
        p = self.mk("sub/whatever.PAK")
        r, _, txt = self.generate([record(p, "4153", FIGHT, name="Original Name [v1].pak")], self.paks)
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(self.entries(txt), {gen.fingerprint(p): "4153"})
        content = open(txt).read()
        self.assertIn("Original Name", content)
        self.assertNotIn(self.tmp, content + open(self.path("out", "table.c")).read())

    def test_unconfirmed_is_refused_by_default(self):
        a, b, c = self.mk("a.pak"), self.mk("b.pak"), self.mk("c.pak")
        recs = [record(a, "4153", OLD), record(b, "4153", NO_FIGHT), record(c, "4153", None)]
        r, out, txt = self.generate(recs, self.paks)
        self.assertEqual(r.returncode, 2)
        self.assertFalse(os.path.exists(out) or os.path.exists(txt))
        self.assertIn("left out, no confirmed fight:  3", r.stdout)
        r, out, txt = self.generate(recs, self.paks, "--allow-unconfirmed")
        self.assertEqual((r.returncode, len(self.entries(txt))), (0, 3))
        self.assertIn("do not release", r.stdout)

    def test_predicate(self):
        ok = gen.confirmed_real_fight
        self.assertTrue(ok({"engine": "4153", "gameplay": FIGHT}))
        for bad in (OLD, NO_FIGHT, {}, None, {"real_fight": "true"}, {"time_to_first_fight_ms": 5},
                    dict(FIGHT, training_only=True), dict(FIGHT, crash=True), dict(FIGHT, load_ok=False),
                    dict(FIGHT, time_to_first_fight_ms=-1)):
            self.assertFalse(ok({"engine": "4153", "gameplay": bad}), bad)
        score = lambda e, g: {"engine": e, "gameplay": g}
        self.assertTrue(ok({"engine": "4153", "gameplay": OLD, "engine_scores": [score("4153", FIGHT)]}))
        self.assertFalse(ok({"engine": "4153", "gameplay": OLD, "engine_scores": [score("6391", FIGHT)]}))
        self.assertFalse(ok({"engine": "4153", "gameplay": FIGHT, "engine_scores": [score("4153", NO_FIGHT)]}))

    def test_collision_with_different_engines_is_dropped(self):
        # same size and directory, different content
        a = self.mk("a.pak", files=[("data/x", b"AAAA")])
        b = self.mk("b.pak", files=[("data/x", b"BBBB")])
        c = self.mk("c.pak")
        self.assertEqual(gen.fingerprint(a), gen.fingerprint(b))
        for gameplay_b in (FIGHT, OLD):              # also when only one is confirmed
            r, _, txt = self.generate([record(a, "4153", FIGHT), record(b, "6391", gameplay_b),
                                       record(c, "7555", FIGHT)], self.paks)
            self.assertEqual(self.entries(txt), {gen.fingerprint(c): "7555"}, r.stdout)
            self.assertIn("DROPPED", r.stdout)
        r, _, txt = self.generate([record(a, "4153", FIGHT), record(b, "4153", FIGHT)], self.paks)
        self.assertEqual(self.entries(txt), {gen.fingerprint(a): "4153"})

    def test_same_file_recorded_twice_with_different_engines(self):
        a = self.mk("a.pak")
        recs = [record(a, "4153", FIGHT), record(a, "6391", FIGHT, name="copy.pak")]
        r, _, _ = self.generate(recs, self.paks)
        self.assertIn("dropped, collision:            1", r.stdout)

    def test_bad_records_and_non_pack_files(self):
        a = self.mk("a.pak")
        alt = make_pak(os.path.join(self.paks, "alt.pak"), FILES, magic=b"\x1d\x11\x14\x7f")
        recs = [record(a, "4153", FIGHT), record(alt, "4153", FIGHT)]
        for bad_engine in (None, "auto", 'x"; int y;//'):
            b = self.mk("b%d.pak" % len(recs))
            recs.append(record(b, bad_engine, FIGHT))
        r, _, txt = self.generate(recs, self.paks)
        self.assertEqual(self.entries(txt), {gen.fingerprint(a): "4153"}, r.stdout)
        self.assertIn("not a standard PACK:           1", r.stdout)

    def test_cache(self):
        a = self.mk("a.pak")
        cache = self.path("cache.json")
        recs = [record(a, "4153", FIGHT)]
        r, _, txt = self.generate(recs, self.paks, "--cache", cache)
        self.assertNotIn("(cached)", r.stdout)
        first = open(txt).read()
        r, _, txt = self.generate(recs, self.paks, "--cache", cache)
        self.assertIn("a.pak (cached)", r.stdout)
        self.assertEqual(open(txt).read(), first)
        os.utime(a, ns=(1, 1))                        # changed time: hashed again
        r, _, _ = self.generate(recs, self.paks, "--cache", cache)
        self.assertNotIn("(cached)", r.stdout)
        open(cache, "w").write("{broken")
        r, _, _ = self.generate(recs, self.paks, "--cache", cache)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_paks_are_not_modified(self):
        a = self.mk("a.pak")
        before = (sha(a), os.stat(a).st_mtime_ns, sorted(os.listdir(self.paks)))
        self.generate([record(a, "4153", FIGHT)], self.paks)
        self.assertEqual(before, (sha(a), os.stat(a).st_mtime_ns, sorted(os.listdir(self.paks))))


class Mod(Base):
    """A small playable game shared by the program and core tests."""
    @classmethod
    def setUpClass(cls):
        cls.shared = tempfile.mkdtemp(prefix="kgm_")
        mod = os.path.join(cls.shared, "mod")
        subprocess.run([sys.executable, os.path.join(ROOT, "test", "make_test_mod.py"), mod],
                       check=True, capture_output=True)
        cls.mod = os.path.join(cls.shared, "mod.pak")
        subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), mod, cls.mod],
                       check=True, capture_output=True)
        cls.moddir = mod
        cls.fp = gen.fingerprint(cls.mod)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.shared, True)


class Program(Mod):
    """The built standalone program: priority order and logging."""
    def setUp(self):
        super().setUp()
        if not ARGS.exe:
            self.skipTest("no --exe")
        self.exe = self.path("app", "romsetbor")
        shutil.copy(ARGS.exe, self.exe)
        self.game = self.path("lib", "Some Game.pak")
        shutil.copy(self.mod, self.game)
        self.env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        self.env.pop("ROMSETBOR_GAMEINFO_DIR", None)

    def listed(self, engine, fp=None):
        write_text(self.path("app", "known_games.txt"), "%s %s Test Mod\n" % (fp or self.fp, engine))

    def launch(self, *extra, game=None):
        """Runs until the engine is running (or the program ends); returns the log."""
        log = self.path("log.txt")
        with open(log, "w") as out:
            p = subprocess.Popen([self.exe, "--save-dir", self.path("save", "x")[:-2], "--video-driver", "sdl",
                                  *extra, game or self.game], stdout=out, stderr=out, env=self.env)
            end = time.time() + 60
            seen = None
            while time.time() < end and p.poll() is None:
                if "Engine choice:" in read_text(log):
                    seen = seen or time.time()
                    if time.time() - seen > 2:
                        break
                time.sleep(0.1)
            self.alive = p.poll() is None
            p.kill()
            p.wait()
        return read_text(log)

    def assertChoice(self, log, engine, why):
        lines = [l for l in log.splitlines() if "Engine choice:" in l]
        self.assertEqual(len(lines), 1, log[-3000:])
        self.assertIn("Engine choice: %s (%s)" % (engine, why), lines[0])
        self.assertTrue(self.alive, "the game did not keep running:\n" + log[-3000:])

    def detected(self):
        log = self.launch("--no-known-games")
        return log.split("Engine choice: ")[1].split(" ")[0]

    def other(self):
        return "6391" if self.detected() != "6391" else "4153"

    def test_priority(self):
        engine = self.other()
        self.listed(engine)
        self.assertChoice(self.launch(), engine, "known game")
        self.assertChoice(self.launch("--engine", "7555"), "7555", "user: engine option")
        cfg = self.path("romsetbor.ini")
        write_text(cfg, "engine=7735\n")
        self.assertChoice(self.launch("--config", cfg), "7735", "user: engine option")
        write_text(self.game + ".ini", "engine=7555\n")
        self.assertChoice(self.launch(), "7555", "detected")
        os.remove(self.game + ".ini")
        tagged = self.path("lib", "Some Game [ob4153].pak")
        shutil.copy(self.mod, tagged)
        self.assertChoice(self.launch(game=tagged), "4153", "user: file name tag")

    def test_disabled(self):
        engine, normal = self.other(), self.detected()
        self.listed(engine)
        self.assertChoice(self.launch("--no-known-games"), normal, "detected")
        cfg = self.path("romsetbor.ini")
        write_text(cfg, "known-games=off\n")
        self.assertChoice(self.launch("--config", cfg), normal, "detected")

    def test_engine_not_in_build(self):
        normal = self.detected()
        self.listed("9999")
        log = self.launch()
        self.assertIn("not in this build", log)
        self.assertChoice(log, normal, "detected")

    def test_extra_engine(self):
        """6330 is only in romsetbor_full: used there, detection elsewhere."""
        engines = subprocess.run([self.exe, "--list-engines"], capture_output=True, text=True,
                                 env=self.env, timeout=60).stdout.split()
        normal = self.detected()
        self.listed("6330")
        log = self.launch()
        if "6330" not in engines:
            self.assertIn("not in this build", log)
            self.assertChoice(log, normal, "detected")
            return
        self.assertIn("Engine choice: 6330 (known game)", log)
        log = self.launch("--auto-legacy")
        self.assertIn("not used with auto-legacy", log)
        self.assertIn("(detected)", log)

    def test_folder_and_zip_use_detection(self):
        self.listed(self.other())
        self.assertIn("(detected)", self.launch(game=self.moddir))
        z = self.path("lib", "g.zip")
        import zipfile
        with zipfile.ZipFile(z, "w") as f:
            f.write(self.mod, "g.pak")
        self.assertIn("(detected)", self.launch(game=z))

    def test_tested_engine_that_fails_falls_back_to_detection(self):
        # a pak that makes every engine fail: both choices must be tried
        bad = self.pak("lib/bad.pak", [("data/models.txt", b"know x data/missing.txt\n")])
        self.listed("4153", gen.fingerprint(bad))
        log = self.launch(game=bad)
        self.assertIn("Engine choice: 4153 (known game)", log)
        self.assertIn("could not load the game; detecting", log)
        self.assertIn("(detected)", log)

    def saves(self, engine, name, data=b"x"):
        folder = self.path("save", "OpenBOR", engine.split("_")[0], "Saves", name)
        with open(folder, "wb") as f:
            f.write(data)
        return folder

    def test_progress_under_another_engine_keeps_detection(self):
        """A new engine pick must never hide saved games, high scores or states."""
        engine, normal = self.other(), self.detected()
        self.listed(engine)
        old, new = normal.split("_")[0], engine.split("_")[0]
        # the settings file is written by every launch: it is not progress
        self.saves(old, "Some Game.cfg")
        self.saves(old, "Another Game.sav")
        self.assertChoice(self.launch(), engine, "known game")
        head = struct.pack("<II16sQ", 0x31545352, 2, old.encode(), 1)
        size = os.path.getsize(self.game)
        for name, data in (("Some Game.sav", b"x"), ("Some Game.hi", b"x"), ("Some Game.scr", b"x"),
                           ("state_slot_03.rbst", head + struct.pack("<Q", size) + bytes(16))):
            made = self.saves(old, name, data)
            log = self.launch()
            self.assertIn("your saved progress is under engine %s" % old, log, name)
            self.assertChoice(log, normal, "detected")
            self.assertChoice(self.launch("--engine", engine), engine, "user: engine option")
            # progress under the tested engine too: the table applies again
            both = self.saves(new, "Some Game.hi")
            self.assertChoice(self.launch(), engine, "known game")
            os.remove(both)
            os.remove(made)
        # another game's state, and a damaged one, do not count
        self.saves(old, "state_slot_01.rbst", head + struct.pack("<Q", size + 1) + bytes(16))
        self.saves(old, "state_slot_02.rbst", b"short")
        self.assertChoice(self.launch(), engine, "known game")

    def detect_build(self, *extra):
        p = subprocess.run([self.exe, "--save-dir", self.path("save", "x")[:-2], *extra],
                           capture_output=True, text=True, env=self.env, timeout=60)
        return json.loads(p.stdout) if p.stdout.strip() else None

    def test_detect_build(self):
        plain = self.detect_build("--detect-build", self.game)
        self.assertNotIn("known_game", plain)
        engine = self.other()
        self.listed(engine)
        known = self.detect_build("--detect-build", self.game)
        self.assertEqual(known.pop("known_game"),
                         {"engine": engine, "title": "Test Mod", "source": "file", "available": True})
        self.assertEqual(known, plain)            # everything else is unchanged
        self.assertNotIn("known_game", self.detect_build("--detect-build", self.game, "--no-known-games"))
        out = self.path("batch.json")
        self.detect_build("--detect-build-batch", os.path.dirname(self.game), out)
        self.assertEqual(json.load(open(out))["results"][0]["known_game"]["engine"], engine)
        self.listed("9999")
        self.assertFalse(self.detect_build("--detect-build", self.game)["known_game"]["available"])


class Core(Mod):
    """The libretro core through test/frontend.c."""
    def test_core(self):
        if not ARGS.core:
            self.skipTest("no --core")
        front = self.path("frontend")
        subprocess.run([os.environ.get("CC", "gcc"), "-O1", "-I" + os.path.join(ROOT, "deps", "libretro-common", "include"),
                        "-o", front, os.path.join(ROOT, "test", "frontend.c"), "-ldl", "-lm"], check=True)

        def run(name, **env):
            work = self.path(name, "x")[:-2]
            if env.pop("listed", None):
                os.makedirs(os.path.join(work, "save"))
                write_text(os.path.join(work, "save", "known_games.txt"), "%s 6391 Test Mod\n" % self.fp)
            p = subprocess.run([front, os.path.abspath(ARGS.core), self.mod, work, "120"],
                               capture_output=True, text=True, timeout=120, env=dict(os.environ, **env))
            return p.stdout + p.stderr

        log = run("a", listed=True)
        self.assertIn("Engine choice: 6391 (known game)", log)
        self.assertIn("Engine choice: 6391 (known game)", run("b", listed=True, OPENBOR_ENGINE="auto"))
        self.assertIn("Engine choice: 7555 (user: engine option)", run("c", listed=True, OPENBOR_ENGINE="7555"))
        self.assertIn("(detected)", run("d"))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe")
    ap.add_argument("--core")
    ARGS, rest = ap.parse_known_args()
    unittest.main(argv=[sys.argv[0]] + rest, verbosity=2, warnings="ignore")
