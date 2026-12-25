#!/usr/bin/env python3
"""Save states of the libretro core, engine by engine, with a small test game.

    python3 test/test_libretro_states.py --core ./romsetbor_libretro.so
    python3 test/test_libretro_states.py --core ./romsetbor_full_libretro.so --engines all

Windows build under Wine:

    python3 test/test_libretro_states.py --core romsetbor_libretro.dll \\
        --cc x86_64-w64-mingw32-gcc --runner wine

Needs a C compiler, Python with Pillow, and ffmpeg.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from test_extra_states import make_mod  # noqa: E402  (the same test game)

# 6330-LNS is left out: these mods have no player model, which it refuses.
MAIN = "3711 4153 6330 6391 7555 7735 8025 8025_webm".split()
START = 800     # by now the test game is in a level with enemies
N = 320         # frames compared after a load


def engine_list(which):
    if which == "main":
        return MAIN
    if which == "all":
        extra = [l.split() for l in open(os.path.join(ROOT, "tools", "engines_extra.txt"))
                 if not l.startswith("#")]
        return MAIN + [x[0] for x in extra if len(x) == 2]
    return which.split()


class Out(object):
    def __init__(self, rc, out, err):
        self.rc, self.out, self.err = rc, out, err
        self.hashes = [tuple(m) for m in re.findall(r"^H (\d+) (\w+) (\w+)", out, re.M)]
        self.saves = re.findall(r"^SAVE (\w+) size=(\d+) ms=([\d.]+)", out, re.M)
        self.loads = re.findall(r"^LOAD (\w+) ms=([\d.]+)", out, re.M)
        self.msgs = re.findall(r"^MSG (.*)", out, re.M)


class Tester(object):
    def __init__(self, args, work):
        self.args, self.work = args, work
        self.win = args.core.endswith(".dll")
        self.host = os.path.join(work, "lr_state_host" + (".exe" if self.win else ""))
        cmd = [args.cc, "-O2", "-o", self.host, os.path.join(HERE, "lr_state_host.c"),
               "-I" + os.path.join(ROOT, "deps", "libretro-common", "include")]
        subprocess.run(cmd + (["-static"] if self.win else ["-ldl"]), check=True)

    def path(self, p):
        return "Z:" + p.replace("/", "\\") if self.args.runner and self.win else p

    def __call__(self, engine, game, save, *ops, **env):
        os.makedirs(save, exist_ok=True)
        fixed = []
        for op in ops:
            k, _, v = op.partition("=")
            if k in ("save", "load", "rm", "open", "maps"):
                v = self.path(v)
            elif k == "mv":
                v = ",".join(self.path(x) for x in v.split(","))
            fixed.append(k + ("=" + v if v else ""))
        cmd = [self.host, self.path(os.path.abspath(self.args.core)), self.path(game),
               self.path(save), engine] + fixed
        if self.args.runner:
            cmd = self.args.runner.split() + cmd
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                               env=dict(os.environ, **env), timeout=900)
        except subprocess.TimeoutExpired:
            return Out(-999, "", "timeout")
        return Out(p.returncode, p.stdout.replace("\r", ""), p.stderr.replace("\r", ""))


def flip(data, at):
    d = bytearray(data)
    d[at] ^= 1
    return bytes(d)


def test_engine(engine, run, paks):
    png = engine.startswith("8025")
    a, b = paks[png]
    work = os.path.join(run.work, engine)
    save, state = work + "/save", work + "/a.state"
    os.makedirs(work, exist_ok=True)
    bad, info = [], {}

    def check(name, ok, detail=""):
        if not ok:
            bad.append(name)
            text = detail if isinstance(detail, str) else repr(detail)
            print("    FAIL %s %s: %s" % (engine, name, text[-900:]), flush=True)
        return ok

    def done(r):
        return r.rc == 0 and "\nEND\n" in "\n" + r.out

    # 1. save, play on, load in the same session, play the same again
    r = run(engine, a, save, "run=%d" % START, "size", "save=" + state, "hash=%d" % N,
            "load=" + state, "hash=%d" % N)
    if not check("save and load", done(r) and [s[0] for s in r.saves] == ["ok"]
                 and [x[0] for x in r.loads] == ["ok"], r.out[-600:] + r.err[-600:]):
        return bad, info
    after = r.hashes[:N]
    check("same session: %d frames equal" % N, len(r.hashes) == 2 * N and after == r.hashes[N:],
          next((x for x in zip(after, r.hashes[N:]) if x[0] != x[1]), len(r.hashes)))
    check("the picture moves", len(set(h[1] for h in after)) > 20, len(set(h[1] for h in after)))
    with open(state, "rb") as f:
        data = f.read()
    info = dict(size_mb=int(r.saves[0][1]) >> 20, save_ms=float(r.saves[0][2]),
                load_ms=float(r.loads[0][1]),
                packed_kb=len(data.rstrip(b"\0")) // 1024)
    enemies = os.path.join(save, "OpenBOR", engine.split("_")[0], "Logs", "OpenBorLog.txt")
    log = open(enemies, errors="replace").read() if os.path.exists(enemies) else ""
    check("in a level with 4 entities", re.search(r"^E 3 ", log, re.M) is not None, "no entity 3 logged")

    # 2. load after closing and starting again, while the new session is still
    # at its logo screens
    q = run(engine, a, save, "run=20", "load=" + state, "hash=%d" % N)
    check("after a restart", done(q) and [x[0] for x in q.loads] == ["ok"], q.out[-600:] + q.err[-600:])
    check("after a restart: %d frames equal" % N, q.hashes == after,
          next((x for x in zip(after, q.hashes) if x[0] != x[1]), len(q.hashes)))

    # 3. the same with an unpacked game, whose files are open one by one
    folder = os.path.join(work, "Folder Game")
    shutil.copytree(os.path.join(os.path.dirname(a), "src_A"), folder)
    fs = work + "/f.state"
    r1 = run(engine, folder, work + "/fsave", "run=%d" % START, "save=" + fs, "hash=100")
    q1 = run(engine, folder, work + "/fsave", "run=20", "load=" + fs, "hash=100")
    check("folder game after a restart", done(q1) and [x[0] for x in q1.loads] == ["ok"]
          and len(r1.hashes) == 100 and q1.hashes == r1.hashes, q1.out[-600:] + q1.err[-600:])
    # a file the state needs has gone: refused after all, and nothing changed
    base = run(engine, folder, work + "/fsave", "run=%d" % (START + 130), "hash=100")
    music = folder + "/data/music/remix.ogg"
    x = run(engine, folder, work + "/fsave", "run=%d" % START, "save=" + fs, "run=130",
            "mv=%s,%s.away" % (music, music), "load=" + fs, "hash=100")
    if "MV failed" in x.out:    # Windows does not let an open file be moved away
        info["missing_file"] = "not-testable-here"
    else:
        check("missing file: refused, game unchanged",
              done(x) and [y[0] for y in x.loads] == ["refused"] and len(x.hashes) == 100
              and [h[1] for h in x.hashes] == [h[1] for h in base.hashes],
              x.out[-900:] + x.err[-900:])

    # 4. refusals: the game carries on exactly as if nothing had been asked
    plain = run(engine, a, save, "run=%d" % START, "hash=60").hashes
    cases = [("truncated", data[:len(data) // 2], "wrong size"),
             ("short header", data[:20], "truncated"),
             ("longer", data + b"\0" * 4096, "wrong size"),
             ("damaged header", flip(data, 60), "corrupt"),
             ("damaged data", flip(data, 2000), "checksum"),
             ("all zeros", bytes(len(data)), "empty one"),
             ("not a state", b"RST1" + os.urandom(100000), "Not a RomsetBOR")]
    ops = ["run=%d" % START]
    for i, (name, content, _) in enumerate(cases):
        with open("%s/bad%d" % (work, i), "wb") as f:
            f.write(content)
        ops.append("load=%s/bad%d" % (work, i))
    x = run(engine, a, save, *(ops + ["hash=60"]))
    y = run(engine, a, save, "run=%d" % START, "small=4096", "run=12", "small=100", "hash=20")
    check("state too big for the buffer: refused, game goes on",
          done(y) and y.out.count("SMALL refused") == 2 and len(y.hashes) == 20
          and any("does not fit" in m for m in y.msgs), y.out[-900:])
    check("bad files refused", done(x) and [y[0] for y in x.loads] == ["refused"] * len(cases),
          x.out[-900:])
    check("bad files: game unchanged", x.hashes == plain and len(plain) == 60, len(x.hashes))
    for name, _, message in cases:
        check(name + " message", any(message in m for m in x.msgs), x.msgs)

    def refused(name, message, engine_, game, savedir, **env):
        y = run(engine_, game, savedir, "run=100", "load=" + state, "hash=60", **env)
        check(name + " refused", done(y) and [z[0] for z in y.loads] == ["refused"]
              and any(message in m for m in y.msgs) and len(y.hashes) == 60,
              y.out[:600] + y.err[-600:])

    refused("another game", "different game", engine, b, save)
    refused("other engine", "is for engine", "4153" if engine != "4153" else "6391",
            paks[False][0], save)
    shutil.copy(a, work + "/A.pak")
    refused("renamed or moved game", "moved or renamed", engine, work + "/A.pak", save)
    refused("other save folder", "moved or renamed", engine, a, work + "/save2")
    refused("core at another address", "different memory", engine, a, save,
            LRHOST_BLOCK=run.core_base)
    refused("other build", "different build", engine, a, save, LRHOST_CORE=run.other_core)

    # 5. many rounds (memory must not keep growing), then leave the game, load
    # another, and come back
    x = run(engine, a, save, "run=%d" % START, "rounds=60", "open=" + b, "run=%d" % START,
            "save=" + work + "/b.state", "run=30", "load=" + work + "/b.state", "load=" + state,
            "open=" + a, "run=20", "load=" + state, "hash=%d" % N, "unload")
    m = re.search(r"ROUNDS 60 failed=(\d+) rss_kb_after_5=(\d+) rss_kb_end=(\d+)", x.out)
    check("sixty rounds", m and m.group(1) == "0", x.out[-900:])
    if m:
        grown = int(m.group(3)) - int(m.group(2))
        info["rss_growth_kb"] = grown
        check("no growth over 55 rounds", grown < 20000, "%d kB" % grown)
    check("another game in the same process", done(x) and x.out.count("SAVE ok") == 1
          and [y[0] for y in x.loads] == ["ok", "refused", "ok"], x.out[-900:] + x.err[-900:])
    check("first game again: %d frames equal" % N, x.hashes == after, len(x.hashes))

    # 6. rewind-like and run-ahead use is turned away
    x = run(engine, a, save, "run=%d" % START, "saveevery=60")
    m = re.search(r"SAVEEVERY 60 accepted=(\d+)", x.out)
    check("a save every frame is refused", done(x) and m and int(m.group(1)) <= 7
          and any("rewind" in s for s in x.msgs), x.out[-600:])
    x = run(engine, a, save, "run=%d" % START, "context=1", "save=" + work + "/c.state",
            "load=" + state, "context=3", "save=" + work + "/c.state")
    check("run-ahead and netplay contexts refused", done(x) and x.out.count("SAVE refused") == 2
          and "LOAD refused" in x.out, x.out[-600:])
    return bad, info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core", required=True)
    ap.add_argument("--engines", default="main", help='"main", "all" or a list')
    ap.add_argument("--cc", default="gcc")
    ap.add_argument("--runner", help="program that runs the host, e.g. wine")
    ap.add_argument("--other-core", help="a different build of the core (default: a patched copy)")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    work = tempfile.mkdtemp(prefix="lrstates_")
    run = Tester(args, work)
    # where the Makefile links this core
    full = "full" in os.path.basename(args.core)
    run.core_base = "%x" % (0x2B4000000000 if full else 0x2B0000000000)
    run.other_core = run.path(os.path.abspath(args.other_core or other_build(args.core, work)))
    engines = engine_list(args.engines)
    paks = {}
    for png in (False, True):
        d = os.path.join(work, "png" if png else "gif")
        os.makedirs(d)
        paks[png] = (make_mod(d, "A", "one\n", png), make_mod(d, "B", "another\n", png))

    def one(e):
        start = time.time()
        bad, info = test_engine(e, run, paks)
        print("%s  %-10s %s  (%.0f s)%s" % (
            "PASS" if not bad else "FAIL", e,
            " ".join("%s=%s" % kv for kv in info.items()), time.time() - start,
            "" if not bad else "  " + "; ".join(bad)), flush=True)
        if not bad and not args.keep:
            shutil.rmtree(os.path.join(work, e), ignore_errors=True)
        return bad

    with ThreadPoolExecutor(1 if args.runner else args.jobs) as ex:
        results = list(ex.map(one, engines))
    n = sum(1 for r in results if r)
    print("%d of %d engines failed%s" % (n, len(engines), "  (work kept in %s)" % work
                                         if n or args.keep else ""))
    if not n and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if n else 0


def other_build(core, work):
    """A copy of the core with one byte changed inside a no-operation
    instruction: it behaves the same and is a different build."""
    with open(core, "rb") as f:
        data = bytearray(f.read())
    # nopl 0x0(%rax,%rax,1), the 8-byte padding the compiler puts between code
    at = data.find(bytes.fromhex("0f1f840000000000"), 0x2000)
    assert at > 0, "no padding found"
    data[at + 4] = 1        # the unused displacement
    out = os.path.join(work, "other_" + os.path.basename(core))
    with open(out, "wb") as f:
        f.write(data)
    os.chmod(out, 0o755)
    return out


if __name__ == "__main__":
    sys.exit(main())
