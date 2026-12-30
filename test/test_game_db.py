#!/usr/bin/env python3
"""Tests for the game database lookup (romsetbor_gamedb.txt).

  python3 test/test_game_db.py                    unit + generator tests
  python3 test/test_game_db.py --exe ./romsetbor  ... plus the program
  python3 test/test_game_db.py --core ./romsetbor_libretro.so
                                                  ... plus the libretro core
Needs gcc (CC). Program/core tests also need Pillow and ffmpeg (to make the
synthetic test mod), like test_known_games.py.
"""
import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "tools", "gen_game_lookup.py")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import gen_known_games as kg  # noqa: E402

ARGS = None
ENGINES = ("3711", "4153", "6330", "6330-LNS", "6391", "7555", "7735", "8025", "8025_webm")
LARGE = 500 * 1024 * 1024


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def split_digest(paths):
    h = hashlib.sha256()
    for p in paths:
        with open(p, "rb") as f:
            h.update(hashlib.sha256(f.read()).hexdigest().encode("ascii"))
    return h.hexdigest()


def lookup_text(rows, generated="2026-01-01T00:00:00Z", count=None):
    lines = ["RBGDB1\tgenerated=%s\tcount=%d" % (generated, len(rows) if count is None else count)]
    for row in rows:
        size, sha, engine, name, parts = row
        if isinstance(parts, (list, tuple)):
            parts = ",".join(str(x) for x in parts)
        lines.append("%s\t%s\t%s\t%s\t%s" % (size, sha, engine, name, parts or ""))
    return "\n".join(lines) + "\n"


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="gdb_")
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def path(self, *p):
        full = os.path.join(self.tmp, *p)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        return full

    def write(self, path, data):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        mode = "wb" if isinstance(data, bytes) else "w"
        if mode == "w":
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(data)
        else:
            with open(path, "wb") as f:
                f.write(data)
        return path

    def read(self, path):
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            return f.read()


class Unit(Base):
    """common/game_db.c under AddressSanitizer + UBSan."""
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.mkdtemp(prefix="gdbu_")
        cc = os.environ.get("CC", "gcc")
        cls.exe = os.path.join(cls.build, "gdbt")
        base = ["-std=gnu99", "-g", "-Wall", "-Wextra", "-Werror",
                "-I" + os.path.join(ROOT, "common")]
        sanitized = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
        for extra in (sanitized, []):
            p = subprocess.run([cc, *base, *extra, "-o", cls.exe,
                                os.path.join(ROOT, "test", "test_game_db.c"),
                                os.path.join(ROOT, "common", "game_db.c")],
                               capture_output=True, text=True)
            if p.returncode == 0:
                break
        else:
            raise RuntimeError(p.stdout + p.stderr)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.build, True)

    def run_lookup(self, lookup, file, save, *extra, timeout=120):
        p = subprocess.run([self.exe, "lookup", lookup, file, save, *extra],
                           capture_output=True, text=True, timeout=timeout)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertNotIn("runtime error", p.stderr)
        logs = []
        result = None
        for line in p.stdout.splitlines():
            if line.startswith("log: "):
                logs.append(line[5:])
            elif line:
                result = line
        return result, logs

    def test_missing_and_broken_lookup(self):
        game = self.write(self.path("game.pak"), b"0123456789")
        save = self.path("save", "x")[:-2]
        os.makedirs(save, exist_ok=True)
        good_row = (10, sha256_file(game), "4153", "Game", "")
        self.assertEqual(self.run_lookup(self.path("nope.txt"), game, save)[0], "none")
        self.assertEqual(self.run_lookup(self.write(self.path("missing.txt"), ""),
                                         self.path("absent.pak"), save)[0], "none")
        self.assertEqual(self.run_lookup(self.path("also-missing.txt"), game, save, "off")[0], "none")

        lst = self.path("lookup.txt")
        variants = {
            "empty": b"",
            "no_newline": b"RBGDB1\tgenerated=x\tcount=0",
            "bad_magic": lookup_text([good_row]).replace("RBGDB1", "RBGDB2").encode(),
            "bad_header": b"RBGDB1\tgenerated=x\n",
            "bad_count": lookup_text([good_row], count=2).encode(),
            "missing_row": lookup_text([good_row], count=1).replace(
                "%s\t%s\t4153\tGame\t\n" % (good_row[0], good_row[1]), "").encode(),
            "extra_row": lookup_text([good_row, good_row], count=1).encode(),
            "short_row": lookup_text([good_row]).replace("\tGame\t", "\tGame\tTAB\t").encode(),
            "bad_size": lookup_text([("x", good_row[1], "4153", "Game", "")]).encode(),
            "bad_sha": lookup_text([(10, "abc", "4153", "Game", "")]).encode(),
            "bad_engine": lookup_text([(10, good_row[1], "41 53", "Game", "")]).encode(),
            "null": lookup_text([good_row]).encode() + b"\0",
            "bad_parts": lookup_text([(10, good_row[1], "4153", "Game", [4, 4])]).encode(),
            "bad_parts_trailing": lookup_text([(10, good_row[1], "4153", "Game", "4,6,")]).encode(),
        }
        for name, data in variants.items():
            self.write(lst, data)
            self.assertEqual(self.run_lookup(lst, game, save)[0], "none", name)

        # A valid empty table and the existing table still behave normally.
        self.write(lst, b"RBGDB1\tgenerated=x\tcount=0\n")
        self.assertEqual(self.run_lookup(lst, game, save)[0], "none")
        self.write(lst, lookup_text([good_row]).encode())
        self.assertEqual(self.run_lookup(lst, game, save)[0], "match 4153\tGame")
        self.write(lst, lookup_text([good_row]).encode())
        self.assertEqual(self.run_lookup(lst, game, save, "off")[0], "none")

    def test_size_mismatch_does_not_hash_and_hash_mismatch(self):
        game = self.write(self.path("game.pak"), b"hello")
        save = self.path("save", "x")[:-2]
        os.makedirs(save, exist_ok=True)
        lst = self.path("lookup.txt")
        # Correct hash but wrong size: no hash and no cache entry.
        self.write(lst, lookup_text([(6, sha256_file(game), "4153", "Game", "")]).encode())
        self.assertEqual(self.run_lookup(lst, game, save)[0], "none")
        self.assertFalse(os.path.exists(os.path.join(save, "romsetbor_gamedb.cache")))
        # Right size, wrong hash.
        self.write(lst, lookup_text([(5, "0" * 64, "4153", "Game", "")]).encode())
        self.assertEqual(self.run_lookup(lst, game, save)[0], "none")
        self.assertTrue(os.path.exists(os.path.join(save, "romsetbor_gamedb.cache")))

    def test_match_and_cache_by_path_size_mtime(self):
        game = self.write(self.path("game.pak"), b"hello world")
        save = self.path("save", "x")[:-2]
        os.makedirs(save, exist_ok=True)
        lst = self.path("lookup.txt")
        digest = sha256_file(game)
        self.write(lst, lookup_text([(11, digest, "8025_webm", "Some, Game \"x\"", "")]).encode())
        self.assertEqual(self.run_lookup(lst, game, save)[0], 'match 8025_webm\tSome, Game "x"')
        cache = os.path.join(save, "romsetbor_gamedb.cache")
        self.assertIn(digest, self.read(cache))

        st = os.stat(game)
        # Same length, changed content, same mtime: the cached hash is used.
        self.write(game, b"HELLO WORLD")
        os.utime(game, ns=(st.st_atime_ns, st.st_mtime_ns))
        self.assertEqual(self.run_lookup(lst, game, save)[0], 'match 8025_webm\tSome, Game "x"')
        # A different save folder has no cache and hashes the new content.
        save2 = self.path("save2", "x")[:-2]
        os.makedirs(save2, exist_ok=True)
        self.assertEqual(self.run_lookup(lst, game, save2)[0], "none")
        # Changed mtime invalidates the cache entry.
        os.utime(game, ns=(st.st_atime_ns, st.st_mtime_ns + 1000000000))
        self.assertEqual(self.run_lookup(lst, game, save)[0], "none")
        # Changed size invalidates too (and does not match).
        self.write(game, b"HELLO WORLD!")
        self.assertEqual(self.run_lookup(lst, game, save)[0], "none")

    def test_split_lookup_and_cache(self):
        base = self.write(self.path("game.pak"), b"A" * 1000)
        p1 = self.write(self.path("game.pak.001"), b"B" * 2000)
        p2 = self.write(self.path("game.pak.002"), b"C" * 500)
        t0 = 1600000000
        for p in (base, p1, p2):
            os.utime(p, (t0, t0))
        parts = [1000, 2000, 500]
        digest = split_digest([base, p1, p2])
        save = self.path("save", "x")[:-2]
        os.makedirs(save, exist_ok=True)
        lst = self.path("lookup.txt")
        self.write(lst, lookup_text([(3500, digest, "7555", "Split Game", parts)]).encode())
        self.assertEqual(self.run_lookup(lst, base, save)[0], "match 7555\tSplit Game")

        # Cache hit for a split pak: changed parts with same lengths and mtimes.
        for p, ch in ((base, b"X"), (p1, b"Y"), (p2, b"Z")):
            with open(p, "r+b") as f:
                f.seek(0)
                f.write(ch)
            os.utime(p, (t0, t0))
        self.assertEqual(self.run_lookup(lst, base, save)[0], "match 7555\tSplit Game")
        # A changed part mtime invalidates the cached split hash.
        os.utime(p1, (t0 + 2, t0 + 2))
        self.assertEqual(self.run_lookup(lst, base, save)[0], "none")

        # Missing part and wrong part size: no match and no hashing cache entry.
        save3 = self.path("save3", "x")[:-2]
        os.makedirs(save3, exist_ok=True)
        os.remove(p2)
        self.assertEqual(self.run_lookup(lst, base, save3)[0], "none")
        self.assertFalse(os.path.exists(os.path.join(save3, "romsetbor_gamedb.cache")))
        self.write(p2, b"C" * 499)
        os.utime(p2, (t0, t0))
        self.assertEqual(self.run_lookup(lst, base, save3)[0], "none")
        # Single-file row must not be matched by concatenating split parts.
        self.write(lst, lookup_text([(3500, sha256_bytes(b"A" * 1000 + b"B" * 2000 + b"C" * 500),
                                     "4153", "Whole", "")]).encode())
        self.write(p2, b"C" * 500)
        self.assertEqual(self.run_lookup(lst, base, save3)[0], "none")
        # A base file whose own size equals the split total is not a split match.
        lone = self.write(self.path("lone.pak"), b"D" * 3500)
        self.write(lst, lookup_text([(3500, digest, "7555", "Split Game", parts)]).encode())
        self.assertEqual(self.run_lookup(lst, lone, save3)[0], "none")

    def test_large_file_logged_before_hashing(self):
        big = self.path("big.pak")
        with open(big, "wb") as f:
            f.seek(LARGE)
            f.write(b"\0")
        save = self.path("save", "x")[:-2]
        os.makedirs(save, exist_ok=True)
        lst = self.path("lookup.txt")
        # Off-by-one total size: size filter prevents hashing.
        self.write(lst, lookup_text([(LARGE + 2, "0" * 64, "4153", "Big", "")]).encode())
        self.assertEqual(self.run_lookup(lst, big, save)[0], "none")
        self.assertFalse(os.path.exists(os.path.join(save, "romsetbor_gamedb.cache")))
        # Matching size triggers the log line before the hash is computed.
        self.write(lst, lookup_text([(LARGE + 1, "0" * 64, "4153", "Big", "")]).encode())
        result, logs = self.run_lookup(lst, big, save, timeout=180)
        self.assertEqual(result, "none")
        self.assertTrue(any("hashing" in line and "big.pak" in line for line in logs), logs)


def write_database(db, specs):
    """Synthetic database out folder. specs: dicts with id/name/primary/alt."""
    games = os.path.join(db, "games")
    os.makedirs(games, exist_ok=True)
    by_size = {}
    by_sha = {}

    def fp_json(fp, part_index=0):
        out = {
            "pak_file": fp.get("pak_file", "game.pak"),
            "size_bytes": fp["size"],
            "sha256_full": fp["sha"],
            "hash_method": "streamed_sha256",
        }
        if fp.get("parts"):
            out["split"] = True
            out["parts"] = [{
                "file": "part%d" % i, "size_bytes": s,
                "sha256_full": hashlib.sha256(("part%d" % i).encode()).hexdigest(),
            } for i, s in enumerate(fp["parts"])]
        return out

    def working(engine, result="Working"):
        return {"value": engine if result == "Working" else None,
                "test_result": result, "tested": result != "untested",
                "source": "compat_cache", "engine_results": {}}

    for spec in specs:
        gid = spec["id"]
        primary = spec["primary"]
        game = {
            "schema": 1, "generated": "2026-01-01T00:00:00Z", "id": gid,
            "proper_name": {"value": spec.get("name", gid), "source": "info_json"},
            "fingerprint": fp_json(primary),
            "working_engine": working(primary.get("engine"), primary.get("result", "Working")),
        }
        info = {"file": "games/%s.json" % gid, "size_bytes": primary["size"],
                "game_id": gid, "locked": False, "hash_method": "streamed_sha256"}
        if primary.get("index_working"):
            info["working_engine"] = working(primary["index_working"])
        by_sha[primary["sha"]] = info
        by_size.setdefault(str(primary["size"]), []).append(primary["sha"])
        if spec.get("alt"):
            alts = []
            for alt in spec["alt"]:
                afp = fp_json(alt)
                if alt.get("engine") or alt.get("result"):
                    afp["working_engine"] = working(alt.get("engine"), alt.get("result", "Working"))
                alts.append(afp)
                ainfo = {"file": "games/%s.json" % gid, "size_bytes": alt["size"],
                         "game_id": gid, "locked": True, "label": "other revision",
                         "hash_method": "streamed_sha256"}
                if alt.get("index_working"):
                    ainfo["working_engine"] = working(alt["index_working"])
                by_sha[alt["sha"]] = ainfo
                by_size.setdefault(str(alt["size"]), []).append(alt["sha"])
            game["alternate_fingerprints"] = alts
        with open(os.path.join(games, gid + ".json"), "w", encoding="utf-8") as f:
            json.dump(game, f, ensure_ascii=False)
    index = {
        "schema": 1, "generated": "2026-01-01T00:00:00Z",
        "hash_algorithm": "SHA-256", "hash_method": "streamed_sha256",
        "game_count": len(specs), "entry_count": len(by_sha),
        "alternate_fingerprint_entries": sum(len(s.get("alt") or []) for s in specs),
        "by_size": by_size, "by_sha256": by_sha,
    }
    with open(os.path.join(db, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f)
    return index


class Generator(Base):
    def generate(self, db, out, *extra):
        return subprocess.run([sys.executable, GEN, "--db", db, "--out", out,
                               "--generated", "2026-02-03T04:05:06Z", *extra],
                              capture_output=True, text=True, timeout=60)

    def entries(self, path):
        lines = self.read(path).splitlines()
        self.assertTrue(lines[0].startswith("RBGDB1\tgenerated="))
        rows = []
        for line in lines[1:]:
            fields = line.split("\t")
            self.assertEqual(len(fields), 5, repr(line))
            rows.append(fields)
        return lines[0], rows

    def test_only_working_engines_in_table_and_header(self):
        db = self.path("db", "x")[:-2]
        specs = [
            {"id": "ok", "name": "Good Game", "primary": {"size": 100, "sha": "1" * 64, "engine": "4153"}},
            {"id": "lns", "name": "LNS Game", "primary": {"size": 200, "sha": "2" * 64, "engine": "6330-LNS"}},
            {"id": "unknown", "name": "Unknown", "primary": {"size": 300, "sha": "3" * 64, "engine": "9999"}},
            {"id": "broken", "name": "Broken", "primary": {"size": 400, "sha": "4" * 64, "engine": "4153", "result": "Broken"}},
            {"id": "unverified", "name": "Unverified", "primary": {"size": 500, "sha": "5" * 64, "engine": "4153", "result": "LoadsUnverified"}},
            {"id": "untested", "name": "Untested", "primary": {"size": 600, "sha": "6" * 64, "engine": None, "result": "untested"}},
        ]
        write_database(db, specs)
        out = self.path("out", "romsetbor_gamedb.txt")
        p = self.generate(db, out)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        header, rows = self.entries(out)
        self.assertEqual(header, "RBGDB1\tgenerated=2026-02-03T04:05:06Z\tcount=2")
        self.assertEqual(rows, [
            ["100", "1" * 64, "4153", "Good Game", ""],
            ["200", "2" * 64, "6330-LNS", "LNS Game", ""],
        ])
        raw = open(out, "r", encoding="utf-8", newline="").read()
        self.assertTrue(all(line.endswith("\t") for line in raw.splitlines()[1:]))
        self.assertIn("skipped, no Working engine:   3", p.stdout)
        self.assertIn("skipped, engine not in table: 1", p.stdout)

    def test_alternate_fingerprints_keep_their_own_engine(self):
        db = self.path("db", "x")[:-2]
        write_database(db, [{
            "id": "locked", "name": "Locked Game",
            "primary": {"size": 1000, "sha": "a" * 64, "engine": "4153"},
            "alt": [
                {"size": 900, "sha": "b" * 64, "engine": "3711"},
                {"size": 800, "sha": "c" * 64, "engine": "7555", "index_working": "7555"},
            ],
        }])
        out = self.path("out", "romsetbor_gamedb.txt")
        p = self.generate(db, out)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        _, rows = self.entries(out)
        self.assertEqual(rows, [
            ["800", "c" * 64, "7555", "Locked Game", ""],
            ["900", "b" * 64, "3711", "Locked Game", ""],
            ["1000", "a" * 64, "4153", "Locked Game", ""],
        ])
        self.assertIn("alternate fingerprints:       2", p.stdout)

    def test_split_parts_and_name_sanitizing(self):
        db = self.path("db", "x")[:-2]
        write_database(db, [
            {"id": "split", "name": 'Split\tGame\n"Name"',
             "primary": {"size": 6000, "sha": "d" * 64, "engine": "4153", "parts": [1000, 2000, 3000]}},
            {"id": "single", "name": "Single",
             "primary": {"size": 10, "sha": "e" * 64, "engine": "3711"}},
        ])
        out = self.path("out", "romsetbor_gamedb.txt")
        p = self.generate(db, out)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        _, rows = self.entries(out)
        by_sha = {r[1]: r for r in rows}
        split_row = by_sha["d" * 64]
        single_row = by_sha["e" * 64]
        self.assertEqual(split_row[4], "1000,2000,3000")
        self.assertIn('Split Game "Name"', split_row[3])
        self.assertEqual(single_row[4], "")
        self.assertIn("split paks:                   1", p.stdout)

    def test_refuses_incomplete_database_and_keeps_old_output(self):
        db = self.path("db", "x")[:-2]
        write_database(db, [{
            "id": "one", "name": "One",
            "primary": {"size": 10, "sha": "1" * 64, "engine": "4153"},
        }])
        out = self.path("out", "romsetbor_gamedb.txt")
        self.write(out, "OLD\n")
        # Missing referenced game file.
        os.remove(os.path.join(db, "games", "one.json"))
        p = self.generate(db, out)
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(self.read(out), "OLD\n")
        self.assertFalse([n for n in os.listdir(os.path.dirname(out))
                          if n.startswith(".romsetbor_gamedb_")])
        # Wrong count in index.
        write_database(db, [{
            "id": "one", "name": "One",
            "primary": {"size": 10, "sha": "1" * 64, "engine": "4153"},
        }])
        idx_path = os.path.join(db, "index.json")
        idx = json.load(open(idx_path, encoding="utf-8"))
        idx["game_count"] = 2
        json.dump(idx, open(idx_path, "w", encoding="utf-8"))
        p = self.generate(db, out)
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(self.read(out), "OLD\n")
        # Bad JSON in a game file.
        write_database(db, [{
            "id": "one", "name": "One",
            "primary": {"size": 10, "sha": "1" * 64, "engine": "4153"},
        }])
        self.write(os.path.join(db, "games", "one.json"), "{not json")
        p = self.generate(db, out)
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(self.read(out), "OLD\n")
        # Atomic success replaces it.
        write_database(db, [{
            "id": "one", "name": "One",
            "primary": {"size": 10, "sha": "1" * 64, "engine": "4153"},
        }])
        p = self.generate(db, out)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertTrue(self.read(out).startswith("RBGDB1\t"))

    def test_6330_is_not_rewritten_to_lns(self):
        db = self.path("db", "x")[:-2]
        write_database(db, [{
            "id": "lns", "name": "Final Fight LNS Test",
            "primary": {"size": 42, "sha": "f" * 64, "engine": "6330"},
        }])
        out = self.path("out", "romsetbor_gamedb.txt")
        p = self.generate(db, out)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        _, rows = self.entries(out)
        self.assertEqual(rows[0][2], "6330")


class Integration(Base):
    """The standalone program with a generated lookup file beside it."""
    @classmethod
    def setUpClass(cls):
        cls.shared = tempfile.mkdtemp(prefix="gdbi_")
        moddir = os.path.join(cls.shared, "mod")
        try:
            subprocess.run([sys.executable, os.path.join(ROOT, "test", "make_test_mod.py"), moddir],
                           check=True, capture_output=True)
            cls.mod = os.path.join(cls.shared, "mod.pak")
            subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), moddir, cls.mod],
                           check=True, capture_output=True)
        except Exception as e:
            shutil.rmtree(cls.shared, True)
            raise unittest.SkipTest("cannot build the synthetic test mod (needs Pillow and ffmpeg): %s" % e)
        cls.moddir = moddir
        cls.sha = sha256_file(cls.mod)
        cls.size = os.path.getsize(cls.mod)
        cls.fp = kg.fingerprint(cls.mod)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.shared, True)

    def setUp(self):
        if not ARGS.exe:
            self.skipTest("no --exe")
        super().setUp()
        self.exe = self.path("app", "romsetbor.exe" if os.name == "nt" else "romsetbor")
        os.makedirs(os.path.dirname(self.exe), exist_ok=True)
        shutil.copy(ARGS.exe, self.exe)
        self.game = self.path("lib", "Some Game.pak")
        shutil.copy(self.mod, self.game)
        self.runs = 0
        self.env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        for name in ("ROMSET_STUDIO_LAUNCH", "ROMSETBOR_GAMEINFO_DIR", "ROMSETBOR_NETPLAY"):
            self.env.pop(name, None)

    def lookup(self, rows, count=None):
        self.write(os.path.join(os.path.dirname(self.exe), "romsetbor_gamedb.txt"),
                   lookup_text(rows, count=count))

    def row(self, file=None, engine="4153", name="Synthetic Test Mod", sha=None, size=None):
        return (size if size is not None else self.size,
                sha if sha is not None else self.sha,
                engine, name, "")

    def launch(self, *extra, game=None, save=None, exe=None, timeout=60):
        self.runs += 1
        log = self.path("log%d.txt" % self.runs)
        save = save or self.path("save%d" % self.runs, "x")[:-2]
        os.makedirs(save, exist_ok=True)
        cmd = [exe or self.exe, "--save-dir", save, "--video-driver", "sdl",
               *extra, game or self.game]
        kwargs = {}
        if os.name == "nt":
            kwargs["creationflags"] = getattr(subprocess, "CREATE_NO_WINDOW", 0)
            si = subprocess.STARTUPINFO()
            si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            si.wShowWindow = 0
            kwargs["startupinfo"] = si
        with open(log, "wb") as out:
            p = subprocess.Popen(cmd, stdout=out, stderr=subprocess.STDOUT, env=self.env, **kwargs)
            end = time.time() + timeout
            while time.time() < end and p.poll() is None:
                text = self.read(log)
                if "Engine choice:" in text:
                    time.sleep(0.3)
                    break
                time.sleep(0.05)
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(10)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
        return self.read(log)

    def assertChoice(self, log, engine, why):
        lines = [l for l in log.splitlines() if "Engine choice:" in l]
        self.assertEqual(len(lines), 1, log[-3000:])
        self.assertIn("Engine choice: %s (%s)" % (engine, why), lines[0], log[-3000:])

    def detected(self, *extra):
        log = self.launch("--no-known-games", *extra)
        return log.split("Engine choice: ")[1].split(" ")[0]

    def test_all_nine_engine_ids(self):
        for i, engine in enumerate(ENGINES):
            self.lookup([self.row(engine=engine)])
            save = self.path("save_engine_%d" % i)
            log = self.launch(save=save)
            self.assertIn("Game recognised: Synthetic Test Mod (game database, engine %s)" % engine,
                          log, log[-3000:])
            self.assertIn("Engine choice: %s (game database)." % engine, log, log[-3000:])
            self.assertIn("romsetbor_gamedb.cache", os.listdir(save))

    def test_precedence_and_disabling(self):
        normal = self.detected()
        self.lookup([self.row(engine="4153")])
        log = self.launch()
        self.assertChoice(log, "4153", "game database")
        self.assertIn("Game recognised: Synthetic Test Mod (game database, engine 4153)", log)

        # Explicit option.
        log = self.launch("--engine", "7555")
        self.assertChoice(log, "7555", "user: engine option")
        self.assertNotIn("Game recognised:", log)

        # File name tag.
        tagged = self.path("lib", "Some Game [ob7735].pak")
        shutil.copy(self.mod, tagged)
        log = self.launch(game=tagged)
        self.assertChoice(log, "7735", "user: file name tag")
        self.assertNotIn("Game recognised:", log)

        # known_games.txt beside the program.
        self.write(os.path.join(os.path.dirname(self.exe), "known_games.txt"),
                   "%s 6391 Listed Mod\n" % self.fp)
        log = self.launch()
        self.assertChoice(log, "6391", "known game")
        self.assertIn("Listed Mod", log)
        self.assertNotIn("Game recognised:", log)
        os.remove(os.path.join(os.path.dirname(self.exe), "known_games.txt"))

        # Per-game engine= override wins over the database through detection.
        self.write(self.game + ".ini", "engine=7555\n")
        log = self.launch()
        self.assertChoice(log, "7555", "detected")
        self.assertNotIn("Game recognised:", log)
        os.remove(self.game + ".ini")

        # Disabled by --no-known-games and known_games=off.
        log = self.launch("--no-known-games")
        self.assertChoice(log, normal, "detected")
        self.assertNotIn("Game recognised:", log)
        cfg = self.path("romsetbor.ini")
        self.write(cfg, "known-games=off\n")
        log = self.launch("--config", cfg)
        self.assertChoice(log, normal, "detected")
        self.assertNotIn("Game recognised:", log)

        # Broken or missing lookup file: old behaviour.
        self.write(os.path.join(os.path.dirname(self.exe), "romsetbor_gamedb.txt"), "garbage\n")
        log = self.launch()
        self.assertChoice(log, normal, "detected")
        self.assertNotIn("Game recognised:", log)
        os.remove(os.path.join(os.path.dirname(self.exe), "romsetbor_gamedb.txt"))
        log = self.launch()
        self.assertChoice(log, normal, "detected")
        self.assertNotIn("Game recognised:", log)

    def test_database_over_lns_and_safety_checks(self):
        # An LNS-content mod (selectcol in a characters file).
        lnsdir = self.path("modlns", "x")[:-2]
        shutil.copytree(self.moddir, lnsdir, dirs_exist_ok=True)
        self.write(os.path.join(lnsdir, "data", "chars", "hero.txt"), "selectcol 0\n")
        lns = self.path("lib", "LNS Game.pak")
        subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), lnsdir, lns],
                       check=True, capture_output=True)
        lns_sha, lns_size = sha256_file(lns), os.path.getsize(lns)

        self.lookup([])
        log = self.launch(game=lns)
        self.assertChoice(log, "6330-LNS", "LNS game content")

        self.lookup([(lns_size, lns_sha, "4153", "LNS Game", "")])
        log = self.launch(game=lns)
        self.assertChoice(log, "4153", "game database")
        self.assertIn("Game recognised: LNS Game (game database, engine 4153)", log)

        # 6330-LNS is a main engine: --auto-legacy still uses a database match.
        self.lookup([(lns_size, lns_sha, "6330-LNS", "LNS Game", "")])
        log = self.launch("--auto-legacy", game=lns)
        self.assertChoice(log, "6330-LNS", "game database")

        # Engine not in this build.
        self.lookup([self.row(engine="9999")])
        normal = self.detected()
        log = self.launch()
        self.assertIn("not in this build", log)
        self.assertNotIn("Game recognised:", log)
        self.assertChoice(log, normal, "detected")

        # Saved progress under another engine keeps detection.
        self.lookup([self.row(engine="4153")])
        other = "7555" if normal != "7555" else "6391"
        prog = self.path("save_prog", "OpenBOR", other, "Saves", "Some Game.hi")
        self.write(prog, b"x")
        log = self.launch(save=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(prog)))))
        self.assertIn("your saved progress is under engine %s" % other, log)
        self.assertNotIn("Game recognised:", log)
        self.assertChoice(log, normal, "detected")

    def test_cache_hit_for_unchanged_file_and_disabled_cache(self):
        self.lookup([self.row()])
        save = self.path("save_cache")
        log = self.launch(save=save)
        self.assertChoice(log, "4153", "game database")
        cache = os.path.join(save, "romsetbor_gamedb.cache")
        self.assertTrue(os.path.exists(cache))
        size_before = os.path.getsize(cache)
        # Second launch uses the cache (no new cache line) and still matches.
        log = self.launch(save=save)
        self.assertChoice(log, "4153", "game database")
        self.assertEqual(os.path.getsize(cache), size_before)
        # Same size/content changed with restored mtime still matches via cache.
        st = os.stat(self.game)
        data = bytearray(open(self.game, "rb").read())
        pos = data.find(b"# no models")
        self.assertGreater(pos, 0)
        data[pos + 3] = ord("X")
        self.write(self.game, bytes(data))
        os.utime(self.game, ns=(st.st_atime_ns, st.st_mtime_ns))
        log = self.launch(save=save)
        self.assertChoice(log, "4153", "game database")
        # Changed mtime hashes again: the modified file no longer matches.
        os.utime(self.game, ns=(st.st_atime_ns, st.st_mtime_ns + 1000000000))
        log = self.launch(save=save)
        self.assertNotIn("Game recognised:", log)
        self.assertIn("(detected)", log)


class Core(Base):
    """The libretro core finds romsetbor_gamedb.txt beside the core file."""
    @classmethod
    def setUpClass(cls):
        cls.shared = tempfile.mkdtemp(prefix="gdbc_")
        moddir = os.path.join(cls.shared, "mod")
        try:
            subprocess.run([sys.executable, os.path.join(ROOT, "test", "make_test_mod.py"), moddir],
                           check=True, capture_output=True)
            cls.mod = os.path.join(cls.shared, "mod.pak")
            subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), moddir, cls.mod],
                           check=True, capture_output=True)
        except Exception as e:
            shutil.rmtree(cls.shared, True)
            raise unittest.SkipTest("cannot build the synthetic test mod (needs Pillow and ffmpeg): %s" % e)
        cls.sha = sha256_file(cls.mod)
        cls.size = os.path.getsize(cls.mod)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.shared, True)

    def test_core_lookup_beside_core_and_explicit_option(self):
        if not ARGS.core:
            self.skipTest("no --core")
        super().setUp()
        cc = os.environ.get("CC", "gcc")
        front = self.path("frontend.exe" if os.name == "nt" else "frontend")
        cmd = [cc, "-O1", "-I" + os.path.join(ROOT, "deps", "libretro-common", "include"),
               "-o", front, os.path.join(ROOT, "test", "frontend.c")]
        cmd += ["-lm"] if os.name == "nt" else ["-ldl", "-lm"]
        if os.name == "nt":
            cmd.insert(1, "-static")
        subprocess.run(cmd, check=True)
        app = self.path("app", "x")[:-2]
        os.makedirs(app, exist_ok=True)
        core = os.path.join(app, "romsetbor_libretro.dll" if os.name == "nt" else "romsetbor_libretro.so")
        shutil.copy(ARGS.core, core)
        self.write(os.path.join(app, "romsetbor_gamedb.txt"),
                   lookup_text([(self.size, self.sha, "6391", "Core Test Mod", "")]))

        def run(name, **env):
            work = self.path(name)
            kwargs = {}
            if os.name == "nt":
                kwargs["creationflags"] = getattr(subprocess, "CREATE_NO_WINDOW", 0)
                si = subprocess.STARTUPINFO()
                si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                si.wShowWindow = 0
                kwargs["startupinfo"] = si
            e = dict(os.environ)
            e.update(env)
            p = subprocess.run([front, core, self.mod, work, "90"],
                               capture_output=True, text=True, timeout=120, env=e, **kwargs)
            return p.stdout + p.stderr

        log = run("a")
        self.assertIn("Game recognised: Core Test Mod (game database, engine 6391)", log)
        self.assertIn("Engine choice: 6391 (game database)", log)
        self.assertTrue(os.path.exists(os.path.join(self.path("a"), "save", "romsetbor_gamedb.cache")))
        log = run("b", OPENBOR_ENGINE="7555")
        self.assertIn("Engine choice: 7555 (user: engine option)", log)
        self.assertNotIn("Game recognised:", log)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe")
    ap.add_argument("--core")
    ARGS, rest = ap.parse_known_args()
    unittest.main(argv=[sys.argv[0]] + rest, verbosity=2, warnings="ignore")
