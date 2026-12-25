#!/usr/bin/env python3
"""Build RomsetBOR's known-game table from Romset Studio's test results.

  python tools/gen_known_games.py <testresults.json> --paks <folder> [--paks ...]
         [--cache <file>] [--out-c <file>] [--out-txt <file>]
         [--realfight <folder>] [--allow-unconfirmed] [--allow-empty]

  python tools/gen_known_games.py --fingerprint <game.pak>

Paks are matched to test records by the SHA-256 of the whole file, never by
name. The pak folders are only read. Python standard library only.
See docs/known-games.md.
"""
import argparse
import hashlib
import json
import os
import re
import struct
import sys
import unicodedata

MAX_DIRECTORY = 32 * 1024 * 1024        # keep equal to KG_MAX_DIRECTORY
CACHE_VERSION = "RBKG1"
ENGINE_RE = re.compile(r"^[0-9]{4}(_webm|-lns)?$")
CHUNK = 1024 * 1024
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def fingerprint_stream(f):
    """Same value as kg_fingerprint() in common/known_games.c, or None."""
    f.seek(0)
    head = f.read(8)
    if len(head) != 8 or head[:4] != b"PACK" or head[4:] != b"\0\0\0\0":
        return None
    size = f.seek(0, os.SEEK_END)
    if size < 13:
        return None
    f.seek(size - 4)
    tail = f.read(4)
    if len(tail) != 4:
        return None
    directory = struct.unpack("<I", tail)[0]
    if directory < 8 or directory >= size - 4:
        return None
    length = size - 4 - directory
    if length > MAX_DIRECTORY:
        return None
    f.seek(directory)
    table = f.read(length)
    if len(table) != length:
        return None
    return hashlib.sha256(b"RBKG1\n" + struct.pack("<Q", size) + table).hexdigest()


def fingerprint(path):
    with open(path, "rb") as f:
        return fingerprint_stream(f)


# ---------------------------------------------------------------------------
# WHICH TEST RESULTS GO INTO THE TABLE: change only this function if the test
# database renames its fields.
# ---------------------------------------------------------------------------
def confirmed_real_fight(result):
    """True only if the recorded engine was seen in a real fight.

    Field names as written by RomsetBOR's --gameplay-test
    (standalone/gameplay_test.c): gameplay.real_fight,
    gameplay.time_to_first_fight_ms, gameplay.training_only. The older
    "reached_gameplay" / "Gameplay OK" are NOT enough.
    """
    engine = result.get("engine")
    blocks = []
    if isinstance(result.get("gameplay"), dict):
        blocks.append(result["gameplay"])
    for score in result.get("engine_scores") or []:
        if (isinstance(score, dict) and score.get("engine") == engine
                and isinstance(score.get("gameplay"), dict)):
            blocks.append(score["gameplay"])
    seen = False
    for g in blocks:
        # any sign against the chosen engine wins
        if (g.get("real_fight") is False or g.get("training_only") is True
                or g.get("crash") is True or g.get("load_ok") is False):
            return False
        first = g.get("time_to_first_fight_ms")
        if isinstance(first, (int, float)) and first < 0:
            return False
        if g.get("real_fight") is True:
            seen = True
    return seen


def run_verdicts(folder):
    """Romset Studio's gameplay runs: {pak file name, lower case: set of engines
    seen in a real fight}. Reads <folder>/sweep/results.json and
    <folder>/recheck/results.json."""
    rows = {}
    for part in ("sweep", "recheck"):
        path = os.path.join(folder, part, "results.json")
        try:
            with open(path, "r", encoding="utf-8-sig") as f:
                rows[part] = json.load(f)
        except (OSError, ValueError) as e:
            sys.exit("error: cannot read %s: %s" % (path, e))
    out = {}

    def add(row, engine, gameplay):
        name = re.split(r"[\\/]", str(row.get("pak") or row.get("name") or ""))[-1].lower()
        engines = out.setdefault(name, set())
        if (isinstance(gameplay, dict) and gameplay.get("real_fight") is True
                and not gameplay.get("crash")):
            engines.add(str(engine).lower())

    for row in rows["sweep"]:
        add(row, row.get("engine"), row.get("gameplay"))
    for row in rows["recheck"]:
        for run in [row.get("long_run")] + list(row.get("other_engine_runs") or []):
            if isinstance(run, dict):
                add(row, run.get("engine"), run.get("gameplay"))
    return out


def apply_verdicts(by_sha, sha_names, verdicts):
    """A record whose engine was never seen fighting in the run files loses its
    confirmation (it can only remove entries, never add or change one).
    Returns [(title, database engine, engines seen)]."""
    vetoed = []
    for sha, names in sha_names.items():
        seen = [verdicts[n] for n in names if n in verdicts]
        if not seen:
            continue
        engines = set().union(*seen)
        for i, (engine, confirmed, title) in enumerate(by_sha.get(sha, [])):
            if confirmed and engine not in engines:
                by_sha[sha][i] = (engine, False, title)
                vetoed.append((title, engine, sorted(engines)))
    return vetoed


def short_title(name):
    base = re.split(r"[\\/]", name or "")[-1]
    base = re.sub(r"\.(pak|spk)$", "", base, flags=re.I)
    stripped = re.sub(r"\[[^\]]*\]|\([^)]*\)", " ", base)
    if stripped.strip():
        base = stripped
    base = unicodedata.normalize("NFKD", base)
    base = "".join(c for c in base if not unicodedata.combining(c))
    base = "".join(c if 32 <= ord(c) < 127 else "?" for c in base)
    return " ".join(base.split())[:60].strip()


def load_records(path):
    with open(path, "r", encoding="utf-8-sig") as f:
        data = json.load(f)
    records = data.get("records") if isinstance(data, dict) else None
    if isinstance(records, dict):
        records = list(records.values())
    if not isinstance(records, list):
        sys.exit("error: %s has no \"records\"" % path)
    return records


def records_by_sha(records):
    out = {}
    for r in records:
        if not isinstance(r, dict) or not isinstance(r.get("result"), dict):
            continue
        sha = str(r.get("sha256") or "").lower()
        engine = str(r["result"].get("engine") or "").lower()
        if len(sha) == 64 and ENGINE_RE.match(engine):
            out.setdefault(sha, []).append(
                (engine, confirmed_real_fight(r["result"]), short_title(r.get("name"))))
    return out


class Cache:
    """path -> [size, mtime_ns, sha256, fingerprint], so a rerun is quick."""

    def __init__(self, path):
        self.path, self.files, self.dirty = path, {}, 0
        if path and os.path.exists(path):
            try:
                with open(path, "r", encoding="utf-8") as f:
                    data = json.load(f)
                if data.get("version") == CACHE_VERSION:
                    self.files = dict(data.get("files", {}))
            except (OSError, ValueError, AttributeError, TypeError):
                print("warning: cache %s unreadable, starting again" % path)

    def get(self, pak):
        st = os.stat(pak)
        key = os.path.abspath(pak)
        hit = self.files.get(key)
        if (isinstance(hit, list) and len(hit) == 4
                and hit[0] == st.st_size and hit[1] == st.st_mtime_ns):
            return hit[2], hit[3], True
        h = hashlib.sha256()
        with open(pak, "rb") as f:
            while True:
                block = f.read(CHUNK)
                if not block:
                    break
                h.update(block)
            fp = fingerprint_stream(f)
        self.files[key] = [st.st_size, st.st_mtime_ns, h.hexdigest(), fp]
        self.dirty += 1
        if self.dirty >= 10:
            self.save()
        return h.hexdigest(), fp, False

    def save(self):
        if self.path and self.dirty:
            write_file(self.path, json.dumps({"version": CACHE_VERSION, "files": self.files}))
            self.dirty = 0


def write_file(path, text):
    folder = os.path.dirname(os.path.abspath(path))
    os.makedirs(folder, exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    os.replace(tmp, path)


def find_paks(folders):
    seen = set()
    for folder in folders:
        if not os.path.isdir(folder):
            sys.exit("error: not a folder: %s" % folder)
        for root, dirs, files in os.walk(folder):
            dirs.sort()
            for name in sorted(files):
                if name.lower().endswith(".pak"):
                    p = os.path.abspath(os.path.join(root, name))
                    if p not in seen:
                        seen.add(p)
                        yield p


def build_table(by_sha, paks_by_fp, allow_unconfirmed):
    """paks_by_fp: {fingerprint: set of sha256}. Returns (entries, dropped, unconfirmed)."""
    entries, dropped, unconfirmed = [], [], []
    for fp in sorted(paks_by_fp):
        engines, titles, included = set(), [], False
        for sha in sorted(paks_by_fp[fp]):
            records = by_sha.get(sha, [])
            good = [r for r in records if r[1]]
            if good or (allow_unconfirmed and records):
                included = True
            # collisions: a different pak's engine counts even if unconfirmed
            for engine, _, title in (good or records):
                engines.add(engine)
                titles.append(title)
        if not included:
            if engines:
                unconfirmed.append((fp, titles[0]))
        elif len(engines) > 1:
            dropped.append((fp, sorted(engines), sorted(set(titles))))
        else:
            entries.append((fp, engines.pop(), sorted(titles)[0]))
    return entries, dropped, unconfirmed


def c_string(s):
    out = ""
    for c in s:
        if c in '"\\?':                 # '?' too: no trigraphs
            out += "\\" + c
        elif 32 <= ord(c) < 127:
            out += c
        else:
            out += "?"
    return '"%s"' % out


def table_c(entries):
    lines = ["/* Generated by tools/gen_known_games.py: do not edit. */",
             "/* %d games. */" % len(entries),
             '#include "known_games.h"', "",
             "const kg_entry kg_table[] = {"]
    for fp, engine, title in entries:
        data = ",".join("0x" + fp[i:i + 2] for i in range(0, 64, 2))
        lines.append("    { {%s},\n      %s, %s, 0 }," % (data, c_string(engine), c_string(title)))
    if not entries:
        lines.append('    { {0}, "", "", 0 }  /* placeholder: C has no empty arrays */')
    lines += ["};", "const size_t kg_table_count = %d;" % len(entries), ""]
    return "\n".join(lines)


def table_txt(entries):
    lines = ["# RomsetBOR known games: <fingerprint> <engine|none> [title]",
             "# See docs/known-games.md. Entries here override the built-in table."]
    lines += ["%s %s %s" % e for e in entries]
    return "\n".join(lines) + "\n"


def main(argv=None):
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")    # odd names on a Windows console
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("results", nargs="?", help="RomsetStudio.testresults.json")
    ap.add_argument("--paks", action="append", default=[], help="folder of paks (repeatable, searched recursively)")
    ap.add_argument("--realfight", metavar="DIR", help="folder with sweep/ and recheck/ results.json: drop database entries those runs contradict")
    ap.add_argument("--cache", help="hash cache file, keyed by path, size and modification time")
    ap.add_argument("--out-c", default=os.path.join(ROOT, "common", "known_games_table.c"))
    ap.add_argument("--out-txt", default=os.path.join(ROOT, "known_games.generated.txt"))
    ap.add_argument("--allow-unconfirmed", action="store_true", help="TESTING ONLY: include results without a confirmed fight")
    ap.add_argument("--allow-empty", action="store_true", help="write the table even if it has no games")
    ap.add_argument("--fingerprint", metavar="PAK", help="print one pak's fingerprint and exit")
    args = ap.parse_args(argv)

    if args.fingerprint:
        fp = fingerprint(args.fingerprint)
        print(fp or "not a standard PACK file: it cannot be listed")
        return 0 if fp else 1
    if not args.results or not args.paks:
        ap.error("need <testresults.json> and at least one --paks folder")

    by_sha = records_by_sha(load_records(args.results))
    print("%d distinct paks with a tested engine in the database" % len(by_sha))
    verdicts = run_verdicts(args.realfight) if args.realfight else {}
    sha_names = {}
    cache = Cache(args.cache)
    paks = list(find_paks(args.paks))
    paks_by_fp, found, unreadable, not_pack = {}, set(), 0, []
    try:
        for i, pak in enumerate(paks, 1):
            try:
                sha, fp, cached = cache.get(pak)
            except OSError as e:
                print("warning: cannot read %s: %s" % (pak, e))
                unreadable += 1
                continue
            print("[%d/%d] %s%s" % (i, len(paks), os.path.basename(pak), " (cached)" if cached else ""), flush=True)
            if sha in by_sha:
                sha_names.setdefault(sha, set()).add(os.path.basename(pak).lower())
                found.add(sha)
                if fp:
                    paks_by_fp.setdefault(fp, set()).add(sha)
                else:
                    not_pack.append(pak)
    finally:
        cache.save()

    for title, engine, seen in apply_verdicts(by_sha, sha_names, verdicts):
        print("VETOED: %s: the database says %s, the run files saw a fight on %s"
              % (title, engine, " / ".join(seen) or "no engine"))
    entries, dropped, unconfirmed = build_table(by_sha, paks_by_fp, args.allow_unconfirmed)
    for pak in not_pack:
        print("not a standard PACK (detection will be used): %s" % os.path.basename(pak))
    for fp, engines, titles in dropped:
        print("DROPPED, same fingerprint but engines %s: %s" % (" / ".join(engines), "; ".join(titles)))
    print("\npaks scanned:                  %d" % len(paks))
    print("unreadable:                    %d" % unreadable)
    print("tested paks found:             %d" % len(found))
    print("tested paks not found:         %d" % (len(by_sha) - len(found)))
    print("not a standard PACK:           %d" % len(not_pack))
    print("left out, no confirmed fight:  %d" % len(unconfirmed))
    print("dropped, collision:            %d" % len(dropped))
    print("games in the table:            %d" % len(entries))
    if args.allow_unconfirmed:
        print("WARNING: --allow-unconfirmed: this table is for testing, do not release it")
    if not entries and not args.allow_empty:
        print("nothing written (no games; --allow-empty writes an empty table)")
        return 2
    write_file(args.out_c, table_c(entries))
    write_file(args.out_txt, table_txt(entries))
    print("wrote %s\nwrote %s" % (args.out_c, args.out_txt))
    return 0


if __name__ == "__main__":
    sys.exit(main())
