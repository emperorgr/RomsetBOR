#!/usr/bin/env python3
"""Script values outside a table must not crash the engine.

    python3 test/test_script_ranges.py --core ./romsetbor_full_libretro.so
        [--base <older core>] [--frontend test/frontend] [engine ids...]

A synthetic mod (from test_extra_states.py) runs a level script that sets
hostile / candamage / projectilehit with string constants, plain integers and
out-of-range values, and reads or writes other tables with bad indexes. With
--base the values for string constants and plain integers must equal the
older core's. Needs Pillow and ffmpeg.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import test_extra_states as es  # noqa: E402

PROPS = ("candamage", "hostile", "projectilehit")
CONSTS = ('"TYPE_ENEMY"', '"TYPE_NPC"', '"TYPE_OBSTACLE"', '"TYPE_PLAYER"', '"TYPE_SHOT"',
          '"TYPE_ENEMY", "TYPE_PLAYER"', '"ground"', 'openborconstant("TYPE_PLAYER")',
          'openborconstant("TYPE_ENEMY")')
BAD = ("0-510", "1073741823", "0-1", "6", "99999999", "0-2147483641")


def script(body):
    return ('void main(){\n    void n; void e; void v;\n'
            '    if(getglobalvar("done") != NULL()){ return; }\n'
            '    n = getglobalvar("tick"); if(n == NULL()){ n = 0; } n = n + 1; setglobalvar("tick", n);\n'
            '    if(n < 30 || openborvariant("count_entities") < 1){ return; }\n'
            '    setglobalvar("done", 1);\n    e = getentity(0);\n'
            + "".join("    " + line + "\n" for line in body) + '    log("END\\n");\n}\n')


def types_script():
    body = []
    for kind, values in (("N", CONSTS), ("B", BAD)):
        for prop in PROPS:
            for i, value in enumerate(values):
                body.append('changeentityproperty(e, "%s", %s);' % (prop, value))
                body.append('log("%s %s %d " + getentityproperty(e, "%s") + "\\n");' % (kind, prop, i, prop))
    return script(body)


def stepped(body):
    # a line before each step, so a crash shows which call did it
    return script([x for i, line in enumerate(body) for x in ('log("S%d\\n");' % i, line)])


def combo_script():
    # apart from the rest: some engines refuse these property names outright
    return stepped(['v = getplayerproperty(0, "%s", %s);' % (p, n)
                    for p in ("combokey", "inputtime") for n in ("9999999", "0-9999999")])


def ranges_script():
    body = []
    for n in ("9999999", "0-9999999"):
        body += [
            'v = getentityproperty(e, "combostep", %s);' % n,
            'changeentityproperty(e, "combostep", %s, 1);' % n,
            'v = getentityproperty(e, "defense", %s, "factor");' % n,
            'v = getentityproperty(e, "offense", %s);' % n,
            'v = getentityproperty(e, "dropframe", %s);' % n,
            'v = getplayerproperty(%s, "name");' % n,
            'changeplayerproperty(%s, "score", 5);' % n,
            'v = getfilestreamline(%s);' % n,
            'v = getfilestreamargument(%s, 0, "string");' % n,
            'filestreamnextline(%s);' % n,
            'v = getfilestreamposition(%s);' % n,
            'setfilestreamposition(%s, 0);' % n,
            'filestreamappend(%s, "x", 0);' % n,
            'closefilestream(%s);' % n,
        ]
    return stepped(body)


def make_mod(work, name, png, logic):
    old = es.LOGIC
    es.LOGIC = logic
    try:
        return es.make_mod(work, name, name, png)
    finally:
        es.LOGIC = old


def run(args, core, engine, pak, work):
    shutil.rmtree(work, True)
    os.makedirs(work)
    link = os.path.join(work, "mod [ob%s].pak" % engine)
    os.symlink(pak, link)
    keys = ["%d:0:START" % f for f in range(300, args.frames - 300, 300)]
    p = subprocess.run([args.frontend, core, link, os.path.join(work, "r"), str(args.frames)] + keys,
                       capture_output=True, text=True, errors="replace", timeout=900)
    log = "".join(open(f, errors="replace").read()
                  for f in glob.glob(work + "/r/**/OpenBorLog.txt", recursive=True))
    started = "Starting engine %s " % engine in p.stdout + p.stderr
    shutil.rmtree(work, True)
    return p.returncode, started, log


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core", required=True)
    ap.add_argument("--base")
    ap.add_argument("--frontend", default=os.path.join(HERE, "frontend"))
    ap.add_argument("--frames", type=int, default=2500)
    ap.add_argument("engines", nargs="*")
    args = ap.parse_args()
    args.core = os.path.abspath(args.core)
    root = os.path.dirname(HERE)
    engines = args.engines or sorted(os.listdir(os.path.join(root, "engines"))) + ["8025_webm"]
    work = tempfile.mkdtemp(prefix="ranges_")
    paks = {(t, png): make_mod(work, "%s%d" % (t, png), png, s)
            for t, s in (("types", types_script()), ("ranges", ranges_script()), ("combo", combo_script())) for png in (False, True)}
    failed = 0
    for engine in engines:
        png = engine.startswith("8025")
        out = []
        for test in ("types", "ranges", "combo"):
            rc, started, log = run(args, args.core, engine, paks[test, png], os.path.join(work, "run"))
            done = "\nEND" in log
            ok = rc == 0 and started and done
            note = ""
            if not ok:
                lines = [x for x in log.split("\n") if x.strip()]
                note = " rc=%d started=%d end=%d last=%s" % (rc, started, done, lines[-6:])
            if test == "types" and ok:
                values = re.findall(r"^([NB]) (\w+) (\d+) (-?\d+)", log, re.M)
                normal = [v for v in values if v[0] == "N"]
                if len(normal) != len(PROPS) * len(CONSTS) or len(values) != len(PROPS) * (len(CONSTS) + len(BAD)):
                    ok, note = False, " values=%d" % len(values)
                if args.base:
                    brc, _, blog = run(args, os.path.abspath(args.base), engine, paks[test, png],
                                       os.path.join(work, "base"))
                    before = re.findall(r"^(N) (\w+) (\d+) (-?\d+)", blog, re.M)
                    if before != normal:
                        ok, note = False, " normal values differ: before=%d after=%d rc=%d" % (
                            len(before), len(normal), brc)
                    else:
                        note = " same as before (%d values); older core rc=%d end=%d" % (
                            len(normal), brc, "\nEND" in blog)
                if os.environ.get("SHOW"):
                    print(values)
            word = "PASS" if ok else "FAIL"
            if not ok and test == "combo" and rc == 0 and re.search("Combokey is deprecated|is not supported yet", log):
                ok, word, note = True, "NOT-RUN (engine refuses the property)", ""
            failed += not ok
            out.append("%s=%s%s" % (test, word, note))
        print(engine, " ".join(out), flush=True)
    shutil.rmtree(work, True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
