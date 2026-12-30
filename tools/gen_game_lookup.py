#!/usr/bin/env python3
"""Generate romsetbor_gamedb.txt from the OpenBOR game database.

  python tools/gen_game_lookup.py [--db <database>/out]
                                  [--out romsetbor_gamedb.txt]
                                  [--engine-table common/engine_table.h]

The lookup file is written atomically:
  RBGDB1<TAB>generated=<UTC time><TAB>count=<N>
  size<TAB>sha256<TAB>engine<TAB>name<TAB>part_sizes

Only entries whose working_engine test_result is "Working" and whose engine is
present in common/engine_table.h are written. Alternate fingerprints (such as
locked Infection's original and current-file hashes) keep their own working
engine. Split paks store comma-separated part sizes (base .pak first); the
sha256 column is already SHA-256 of the concatenated lowercase part digests.
Python standard library only. The database folder is only read.
"""
import argparse
import datetime
import json
import os
import re
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_DB = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                          "..", "..", "RomsetBOR-database", "out")
TABLE_LINE_RE = re.compile(r'^\s*\{\s*(\d+)\s*,\s*"([^"]+)"\s*,')
ALIAS_LINE_RE = re.compile(r'^\s*\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\}')
SHA_RE = re.compile(r"^[0-9a-fA-F]{64}$")


def read_engine_table(path):
    """Canonical engine names from engine_table.h (and aliases -> canonical)."""
    engines = {}
    aliases = {}
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            m = TABLE_LINE_RE.match(line)
            if m:
                name = m.group(2)
                engines.setdefault(name.lower(), name)
                continue
            a = ALIAS_LINE_RE.match(line)
            if a:
                aliases[a.group(1).lower()] = a.group(2)
    for alias, target in aliases.items():
        if target.lower() in engines:
            engines.setdefault(alias, engines[target.lower()])
    return engines


def clean_name(value):
    text = "" if value is None else str(value)
    out = []
    for ch in text:
        if ord(ch) < 32 or ord(ch) == 127:
            out.append(" ")
        else:
            out.append(ch)
    return "".join(out).strip()


def fingerprint_record(game, sha, size):
    """Find the matching primary or alternate fingerprint record."""
    fp = game.get("fingerprint")
    if isinstance(fp, dict) and str(fp.get("sha256_full", "")).lower() == sha \
            and fp.get("size_bytes") == size:
        return fp, game.get("working_engine")
    for alt in game.get("alternate_fingerprints") or []:
        if not isinstance(alt, dict):
            continue
        if str(alt.get("sha256_full", "")).lower() == sha and alt.get("size_bytes") == size:
            return alt, alt.get("working_engine")
    return None, None


def load_database(db_dir):
    """Read and validate the complete database. Returns (index, entries list)."""
    index_path = os.path.join(db_dir, "index.json")
    games_dir = os.path.join(db_dir, "games")
    try:
        index_stat = os.stat(index_path)
        with open(index_path, "r", encoding="utf-8-sig") as f:
            index = json.load(f)
    except (OSError, ValueError) as e:
        raise RuntimeError("cannot read complete %s: %s" % (index_path, e))
    if not isinstance(index, dict) or index.get("schema") != 1:
        raise RuntimeError("index.json: missing schema 1")
    by_sha = index.get("by_sha256")
    by_size = index.get("by_size")
    if not isinstance(by_sha, dict) or not by_sha:
        raise RuntimeError("index.json: by_sha256 missing or empty")
    if not isinstance(by_size, dict) or not by_size:
        raise RuntimeError("index.json: by_size missing or empty")
    try:
        game_count = int(index["game_count"])
        entry_count = int(index["entry_count"])
    except (KeyError, TypeError, ValueError):
        raise RuntimeError("index.json: game_count/entry_count missing")
    if entry_count != len(by_sha):
        raise RuntimeError("index.json: entry_count %d != by_sha256 %d"
                           % (entry_count, len(by_sha)))
    seen_by_size = 0
    seen_shas = set()
    for size_key, hashes in by_size.items():
        if not isinstance(hashes, list):
            raise RuntimeError("index.json: bad by_size entry %r" % (size_key,))
        for h in hashes:
            info = by_sha.get(h)
            if not isinstance(info, dict):
                raise RuntimeError("index.json: by_size hash %s not in by_sha256" % h)
            if str(info.get("size_bytes")) != str(size_key):
                raise RuntimeError("index.json: size mismatch for %s" % h)
            seen_by_size += 1
            seen_shas.add(h)
    if seen_by_size != entry_count or len(seen_shas) != entry_count:
        raise RuntimeError("index.json: by_size total %d / unique %d != entry_count %d"
                           % (seen_by_size, len(seen_shas), entry_count))
    files = set()
    for h, info in by_sha.items():
        if not SHA_RE.match(str(h)):
            raise RuntimeError("index.json: bad sha256 %r" % (h,))
        if not isinstance(info, dict) or not info.get("file") or not info.get("game_id"):
            raise RuntimeError("index.json: incomplete entry for %s" % h)
        size = info.get("size_bytes")
        if not isinstance(size, int) or size <= 0:
            raise RuntimeError("index.json: bad size for %s" % h)
        files.add(info["file"])
    if len(files) != game_count:
        raise RuntimeError("index.json: game_count %d != files %d" % (game_count, len(files)))
    try:
        on_disk = sorted(n for n in os.listdir(games_dir) if n.endswith(".json"))
    except OSError as e:
        raise RuntimeError("cannot list %s: %s" % (games_dir, e))
    if len(on_disk) != game_count:
        raise RuntimeError("database incomplete: %d games/*.json, index says %d"
                           % (len(on_disk), game_count))

    entries = []
    cache = {}
    db_real = os.path.realpath(db_dir)
    for h in sorted(by_sha):
        info = by_sha[h]
        rel = info["file"].replace("\\", "/")
        full = os.path.realpath(os.path.join(db_dir, rel))
        try:
            inside = os.path.commonpath([db_real, full]) == db_real
        except ValueError:
            inside = False
        if not inside:
            raise RuntimeError("index.json: file escapes database folder: %s" % rel)
        if full not in cache:
            try:
                with open(full, "r", encoding="utf-8-sig") as f:
                    cache[full] = json.load(f)
            except (OSError, ValueError) as e:
                raise RuntimeError("cannot read %s: %s" % (rel, e))
        game = cache[full]
        if not isinstance(game, dict) or game.get("id") != info.get("game_id"):
            raise RuntimeError("%s: id does not match index game_id" % rel)
        size = info["size_bytes"]
        fp, working = fingerprint_record(game, h.lower(), size)
        if fp is None:
            raise RuntimeError("%s: fingerprint %s (%d bytes) not found" % (rel, h, size))
        if not isinstance(working, dict):
            working = info.get("working_engine") if isinstance(info.get("working_engine"), dict) else {}
        entries.append((h.lower(), size, info, game, fp, working))
    try:
        after = os.stat(index_path)
    except OSError as e:
        raise RuntimeError("index.json changed while reading: %s" % e)
    if (after.st_mtime_ns, after.st_size) != (index_stat.st_mtime_ns, index_stat.st_size):
        raise RuntimeError("index.json changed while reading (database is being rebuilt)")
    return index, entries


def build_rows(db_dir, engine_table_path):
    engines = read_engine_table(engine_table_path)
    index, entries = load_database(db_dir)
    rows = {}
    skipped_no_working = 0
    skipped_unknown_engine = 0
    alternate_rows = 0
    split_rows = 0
    for sha, size, info, game, fp, working in entries:
        if not isinstance(working, dict) or working.get("test_result") != "Working":
            skipped_no_working += 1
            continue
        raw_engine = working.get("value")
        if raw_engine is None or str(raw_engine).strip() == "":
            skipped_no_working += 1
            continue
        engine_key = str(raw_engine).strip().lower()
        engine = engines.get(engine_key)
        if not engine:
            skipped_unknown_engine += 1
            continue
        name = ""
        proper = game.get("proper_name")
        if isinstance(proper, dict):
            name = clean_name(proper.get("value"))
        if not name:
            name = clean_name(game.get("id") or info.get("game_id"))
        if not name:
            raise RuntimeError("%s: no game name" % info.get("file"))
        parts_str = ""
        if fp.get("split") is True:
            parts = fp.get("parts")
            if not isinstance(parts, list) or len(parts) < 2:
                raise RuntimeError("%s: split fingerprint without parts" % info.get("file"))
            sizes = []
            for p in parts:
                if not isinstance(p, dict) or not isinstance(p.get("size_bytes"), int) \
                        or p["size_bytes"] <= 0:
                    raise RuntimeError("%s: bad split part" % info.get("file"))
                sizes.append(p["size_bytes"])
            if sum(sizes) != size:
                raise RuntimeError("%s: split part sizes do not add up to %d"
                                   % (info.get("file"), size))
            parts_str = ",".join(str(x) for x in sizes)
            split_rows += 1
        alt_info = info.get("label") or None
        if alt_info:
            alternate_rows += 1
        key = (size, sha)
        row = (size, sha, engine, name, parts_str)
        if key in rows:
            if rows[key] != row:
                raise RuntimeError("conflicting database rows for size %d hash %s" % key)
            continue
        rows[key] = row
    ordered = [rows[k] for k in sorted(rows)]
    stats = {
        "index_entries": len(entries),
        "rows": len(ordered),
        "skipped_no_working": skipped_no_working,
        "skipped_unknown_engine": skipped_unknown_engine,
        "alternate_rows": alternate_rows,
        "split_rows": split_rows,
    }
    return index, ordered, stats


def write_atomic(path, header, rows):
    parent = os.path.dirname(os.path.abspath(path))
    os.makedirs(parent, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=".romsetbor_gamedb_", suffix=".tmp", dir=parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
            f.write(header)
            for size, sha, engine, name, parts in rows:
                f.write("%d\t%s\t%s\t%s\t%s\n" % (size, sha, engine, name, parts))
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    except Exception:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--db", default=DEFAULT_DB, help="database out folder with index.json and games/")
    ap.add_argument("--out", default=os.path.join(ROOT, "romsetbor_gamedb.txt"),
                    help="lookup file to write (default: repository root)")
    ap.add_argument("--engine-table", default=os.path.join(ROOT, "common", "engine_table.h"))
    ap.add_argument("--generated", default=None, help=argparse.SUPPRESS)
    args = ap.parse_args(argv)

    try:
        index, rows, stats = build_rows(args.db, args.engine_table)
    except (OSError, RuntimeError, ValueError, KeyError) as e:
        sys.exit("error: %s" % e)
    generated = args.generated or datetime.datetime.now(datetime.timezone.utc).strftime(
        "%Y-%m-%dT%H:%M:%SZ")
    if "\t" in generated or "\n" in generated:
        sys.exit("error: bad generated timestamp")
    header = "RBGDB1\tgenerated=%s\tcount=%d\n" % (generated, len(rows))
    try:
        write_atomic(args.out, header, rows)
    except OSError as e:
        sys.exit("error: cannot write %s: %s" % (args.out, e))
    print("database entries:               %d" % stats["index_entries"])
    print("rows written:                   %d" % stats["rows"])
    print("  alternate fingerprints:       %d" % stats["alternate_rows"])
    print("  split paks:                   %d" % stats["split_rows"])
    print("  skipped, no Working engine:   %d" % stats["skipped_no_working"])
    print("  skipped, engine not in table: %d" % stats["skipped_unknown_engine"])
    print("wrote %s (generated=%s)" % (args.out, generated))
    return 0


if __name__ == "__main__":
    sys.exit(main())
