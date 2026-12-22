#!/usr/bin/env python3
"""Save states of one engine at a time, in real gameplay with a synthetic mod.

    python3 test/test_extra_states.py --exe ./romsetbor_full --engines "6325 7142"

Linux: gameplay is reached by a small SDL preload shim (needs gcc and
sdl2-config) and restarts run under `setarch -R`. With --runner wine a
Windows build is driven under Wine on an X display (needs xdotool).
Needs Pillow and ffmpeg.

The level's update script logs every entity each tick, so the game after a
load is compared tick by tick with the game after the save, not only by the
picture.
"""
import argparse
import glob
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SHIM = r'''
#define _GNU_SOURCE
#include <dlfcn.h>
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
static long frame;
void SDL_RenderPresent(SDL_Renderer *r)
{
    static void (*real)(SDL_Renderer *);
    if (!real) real = dlsym(RTLD_NEXT, "SDL_RenderPresent");
    frame++;
    real(r);
}
const Uint8 *SDL_GetKeyboardState(int *n)
{
    static const Uint8 *(*real)(int *);
    static Uint8 mine[SDL_NUM_SCANCODES];
    int num = 0;
    const char *e = getenv("KEYS");
    const Uint8 *k;
    if (!real) real = dlsym(RTLD_NEXT, "SDL_GetKeyboardState");
    k = real(&num);
    if (n) *n = num;
    memcpy(mine, k, num);
    while (e && *e)
    {
        long f = atol(e);
        if (frame >= f && frame < f + 8) mine[SDL_SCANCODE_RETURN] = 1;
        e = strchr(e, ',');
        if (e) e++;
    }
    return mine;
}
'''
KEYS = "100,160,220,280,340,460,520"
LOGIC = r'''void main(){
    void n; void i; void e;
    n = getglobalvar("tick"); if(n==NULL()){ n = 0; } n = n + 1; setglobalvar("tick", n);
    log("ENT " + n + "\n");
    /* one short line each: long joined strings crash the oldest builds */
    for(i=0; i<openborvariant("count_entities"); i++){
        e = getentity(i);
        log("E " + i + " " + getentityproperty(e,"x") + " " + getentityproperty(e,"z") + "\n");
        log("H " + i + " " + getentityproperty(e,"health") + "\n");
    }
}
'''


def make_mod(work, name, tag, png):
    sys.path.insert(0, HERE)
    import make_test_mod as m
    from PIL import Image, ImageDraw
    src = os.path.join(work, "src_" + name)
    subprocess.run([sys.executable, os.path.join(HERE, "make_test_mod.py"), src, "--video-mode", "1"]
                   + (["--png"] if png else []), check=True, capture_output=True)
    d, ext = src + "/data", "png" if png else "gif"

    def sprite(path, color):
        im = Image.new("P", (32, 48), 0)
        pal = [0, 0, 0] * 256
        pal[3:6] = color
        pal[6:9] = [255, 255, 255]
        im.putpalette(pal)
        dr = ImageDraw.Draw(im)
        dr.rectangle([8, 4, 23, 47], fill=1)
        dr.rectangle([11, 8, 20, 14], fill=2)
        im.save(path)

    def model(name_, kind, color, extra):
        p = d + "/chars/" + name_
        os.makedirs(p, exist_ok=True)
        sprite(p + "/a." + ext, color)
        sprite(p + "/b." + ext, [c // 2 for c in color])
        t = "name %s\ntype %s\nspeed 10\n%s" % (name_, kind, extra)
        for an in "idle walk jump attack1 pain fall rise".split():
            t += "\nanim %s\n\tloop %d\n\toffset 16 47\n\tdelay 10\n" % (an, an in ("idle", "walk"))
            for f in "ab":
                t += "\tframe data/chars/%s/%s.%s\n" % (name_, f, ext)
        m.write(p + "/%s.txt" % name_, t)

    model("hero", "player", [255, 200, 0], "health 100000\n")
    model("thug", "enemy", [200, 40, 40], "health 100\naggression 100\n")
    m.write(d + "/models.txt", "know hero data/chars/hero/hero.txt\n"
            "know thug data/chars/thug/thug.txt\nload hero\nload thug\n")
    im = Image.new("RGB", (480, 272), (40, 90, 40))
    dr = ImageDraw.Draw(im)
    for x in range(0, 480, 40):
        dr.rectangle([x, 150, x + 20, 271], fill=(90, 90, 90))
    im.convert("P", palette=Image.ADAPTIVE, colors=64).save(d + "/bgs/level." + ext)
    m.make_background(d + "/bgs/select." + ext, 480, 272, "SELECT", 40)
    bg = "data/bgs/level." + ext
    level = ("music data/music/remix.ogg\nbackground %s\npanel %s\npanel %s\norder aaaaab\n"
             "updatescript data/scripts/u.c\ndirection right\n" % (bg, bg, bg))
    for i in range(3):
        level += "spawn thug\n\tcoords %d %d\nat 0\n" % (340 + i * 40, 180 + i * 20)
    level += "group 3 3\nat 0\n"
    m.write(d + "/levels/1.txt", level)
    m.write(d + "/scripts/u.c", LOGIC)
    m.write(d + "/levels.txt", "set SetA\nfile data/levels/1.txt\nz 160 232\n\n"
            "set SetB\nfile data/levels/1.txt\nz 160 232\n")
    with open(d + "/extra.txt", "w") as f:
        f.write(tag)
    if png:
        for f in glob.glob(d + "/**/*.png", recursive=True):
            im = Image.open(f)
            im.load()
            im.putpalette((im.getpalette() + [0] * 768)[:768])
            im.save(f, bits=8)
    pak = os.path.join(work, name + ".pak")
    subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"), src, pak],
                   check=True, capture_output=True)
    return pak


class Result(object):
    def __init__(self, rc, log, engine_log):
        self.rc, self.log, self.engine_log = rc, log, engine_log
        self.hashes = dict((int(a), b) for a, b in
                           re.findall(r"ROMBOR_STATE_HASH frame(\d+) .*?hash=([0-9a-f]+)", log))
        self.ticks = {}
        self.order = []
        self.differs = []
        for block in re.split(r"^ENT ", engine_log, flags=re.M)[1:]:
            lines = block.split("\n")
            n = int(lines[0])
            rest = " | ".join(x.strip() for x in lines[1:] if x.startswith(("E ", "H ")))
            if n in self.ticks and self.ticks[n] != rest:
                self.differs.append(n)
            self.ticks.setdefault(n, rest)
            self.order.append(n)


class Runner(object):
    def __init__(self, args, work):
        self.args, self.work = args, work
        self.wine = bool(args.runner)
        self.shim = None
        if not self.wine:
            self.shim = os.path.join(work, "keys.so")
            with open(os.path.join(work, "keys.c"), "w") as f:
                f.write(SHIM)
            flags = subprocess.check_output(["sdl2-config", "--cflags"], text=True).split()
            subprocess.run(["gcc", "-shared", "-fPIC", "-o", self.shim,
                            os.path.join(work, "keys.c"), "-ldl"] + flags, check=True)

    def __call__(self, engine, pak, save, ops, play=False, extra=(), limit=None):
        base = os.path.join(self.work, save)
        os.makedirs(base, exist_ok=True)
        env = dict(os.environ, ROMSETBOR_STATE_TEST=ops, SDL_AUDIODRIVER="dummy")
        cmd = [os.path.abspath(self.args.exe), "--save-dir", base, "--video-driver", "sdl",
               "--engine", engine] + list(extra) + [pak]
        stop = threading.Event()
        if self.wine:
            cmd = self.args.runner.split() + cmd
            if play:
                def press():
                    end = time.time() + 14
                    while time.time() < end and not stop.is_set():
                        # held a little: the engine reads the key state each frame.
                        # "a" is attack: it accepts menus and, unlike Enter, does
                        # not pause the game once play has started
                        subprocess.run("xdotool search --name . windowfocus 2>/dev/null; "
                                       "xdotool keydown a sleep 0.12 keyup a", shell=True,
                                       capture_output=True)
                        stop.wait(0.7)
                threading.Thread(target=press, daemon=True).start()
        else:
            env["SDL_VIDEODRIVER"] = "dummy"
            if play:
                env.update(KEYS=KEYS, LD_PRELOAD=self.shim)
            cmd = ["setarch", platform.machine(), "-R"] + cmd
            if limit:
                cmd = ["sh", "-c", 'ulimit -n %d; exec "$@"' % limit, "sh"] + cmd
        for f in glob.glob(base + "/OpenBOR/*/Logs/OpenBorLog.txt"):
            os.remove(f)
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, errors="replace", env=env,
                               timeout=600)
            rc, log = p.returncode, p.stdout + p.stderr
        except subprocess.TimeoutExpired:
            rc, log = -999, "timeout"
        stop.set()
        engine_log = "".join(open(f, errors="replace").read()
                             for f in glob.glob(base + "/OpenBOR/*/Logs/OpenBorLog.txt"))
        return Result(rc, log, engine_log)


def test_engine(engine, run, work, paks, others):
    png = engine.startswith("8025")
    a, b = paks[png]
    s = 1500 if run.wine else 800
    bad = []

    def check(name, ok, detail=""):
        if not ok:
            bad.append(name)
            print("    FAIL %s %s: %s" % (engine, name, str(detail)[-600:]), flush=True)

    def slots(save, game):
        return glob.glob(os.path.join(work, save, "OpenBOR", "*", "Saves", "states",
                                      game + "-*", "state_slot_01.rbst"))

    after = [1, 100, 320]
    # 1. save, play on, load in the same process, play the same again
    ops = "%d:save;" % s + "".join("%d:hash;" % (s + k) for k in after)
    ops += "%d:load;" % (s + 340) + "".join("%d:hash;" % (s + 340 + k) for k in after)
    ops += "%d:quit" % (s + 700)
    r = run(engine, a, engine + "/s", ops, play=True)
    check("same process runs", r.rc == 0 and "Saved state 1" in r.log and "Loaded state 1" in r.log,
          r.log)
    if bad:
        return bad
    entities = max((v.count("E ") for v in r.ticks.values()), default=0)
    check("in gameplay with 4 entities", entities >= 4, "%d entities" % entities)
    check("enemies move", len(set(r.ticks.values())) > 20, len(set(r.ticks.values())))
    for k in after:
        check("picture %d frames after load" % k,
              r.hashes.get(s + k) and r.hashes.get(s + k) == r.hashes.get(s + 340 + k),
              (r.hashes.get(s + k), r.hashes.get(s + 340 + k)))
    repeated = len(r.order) - len(r.ticks)
    check("ticks replayed after load", repeated >= 300, repeated)
    check("entities equal tick by tick (same process)", not r.differs, r.differs[:5])

    # 2. load after a restart, in a process that is still at the title screen
    ops = "300:load;" + "".join("%d:hash;" % (300 + k) for k in after) + "700:quit"
    q = run(engine, a, engine + "/s", ops)
    check("load after restart", q.rc == 0 and "Loaded state 1" in q.log, q.log)
    for k in after:
        check("picture %d frames after restart load" % k,
              q.hashes.get(300 + k) == r.hashes.get(s + k),
              (q.hashes.get(300 + k), r.hashes.get(s + k)))
    common = set(q.ticks) & set(r.ticks)
    check("entities equal tick by tick (restart)",
          len(common) >= 300 and all(q.ticks[n] == r.ticks[n] for n in common),
          (len(common), [n for n in sorted(common) if q.ticks[n] != r.ticks[n]][:5]))

    # 2b. a folder game reads its files directly, so the music and other open
    # handles have to be opened again from their paths after a restart
    folder = os.path.join(os.path.dirname(a), "src_A")
    r2 = run(engine, folder, engine + "/f", "%d:save;%d:hash;%d:quit" % (s, s + 100, s + 110), play=True)
    q2 = run(engine, folder, engine + "/f", "300:load;400:hash;500:quit")
    common = set(q2.ticks) & set(r2.ticks)
    check("folder game after restart", r2.rc == 0 and q2.rc == 0 and "Loaded state 1" in q2.log
          and q2.hashes.get(400) == r2.hashes.get(s + 100)
          and all(q2.ticks[n] == r2.ticks[n] for n in common) and len(common) >= 100,
          q2.log + str((r2.hashes, q2.hashes, len(common))))

    # 3. refusals: the game must carry on as if nothing was asked
    good = slots(engine + "/s", "A")
    check("slot file", len(good) == 1, good)
    if bad:
        return bad
    with open(good[0], "rb") as f:
        data = f.read()

    def refused(name, content, engine_, pak, save, game, message):
        first = run(engine_, pak, save, "100:save;110:quit")
        files = slots(save, game)
        check(name + " (set-up)", len(files) == 1, first.log)
        if len(files) != 1:
            return
        where = files[0]
        with open(where, "wb") as f:
            f.write(content)
        x = run(engine_, pak, save, "300:load;600:hash;610:quit")
        check(name + " refused", x.rc == 0 and "Loaded state" not in x.log and message in x.log
              and 600 in x.hashes, x.log)
        with open(where, "rb") as f:
            check(name + " file left alone", f.read() == content)

    # a file that is not this game's (or engine's) is never read: the slot is
    # taken as empty and the file is left where it is
    refused("another game", data, engine, b, engine + "/g", "B", "slot is empty")
    refused("truncated", data[:len(data) // 2], engine, a, engine + "/t", "A", "corrupt")
    refused("short header", data[:20], engine, a, engine + "/t2", "A", "corrupt")
    flipped = bytearray(data)
    flipped[len(flipped) // 2] ^= 1
    refused("damaged", bytes(flipped), engine, a, engine + "/d", "A", "checksum")
    other = others[engine]
    if other:
        refused("state of this engine on %s" % other, data, other, a, engine + "/o", "A",
                "slot is empty")

    # 4. rewind, then play on
    r = run(engine, a, engine + "/r",
            "%d:rewind_hold_on;%d:rewind_hold_off;%d:hash;%d:quit" % (s, s + 40, s + 500, s + 510),
            play=True, extra=["--rewind"])
    m = re.search(r"rewind: hold \((\d+) steps", r.log)
    check("rewind", r.rc == 0 and m and int(m.group(1)) > 0 and (s + 500) in r.hashes, r.log)
    check("rewind went back", len(r.order) - len(r.ticks) >= 30, len(r.order) - len(r.ticks))
    check("entities equal after rewind", not r.differs, r.differs[:5])

    # 5. thirty save/load rounds with few file handles allowed (the test
    # script holds 64 steps at most)
    ops = "".join("%d:save;%d:load;" % (s + i * 8, s + i * 8 + 4) for i in range(30))
    ops += "%d:hash;%d:quit" % (s + 700, s + 710)
    r = run(engine, a, engine + "/l", ops, play=True, limit=28)
    check("thirty rounds", r.rc == 0 and r.log.count("Loaded state 1") == 30
          and "failed" not in r.log and "refused" not in r.log and (s + 700) in r.hashes, r.log)
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--engines", required=True)
    ap.add_argument("--other", help="engine used for the wrong-engine case (default: the next one)")
    ap.add_argument("--runner", help="program that runs the exe, e.g. wine")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    work = tempfile.mkdtemp(prefix="states_")
    run = Runner(args, work)
    engines = args.engines.split()
    paks = {False: (make_mod(work, "A", "one\n", False), make_mod(work, "B", "another\n", False))}
    if any(e.startswith("8025") for e in engines):
        os.makedirs(work + "/png")
        paks[True] = (make_mod(work + "/png", "A", "one\n", True),
                      make_mod(work + "/png", "B", "another\n", True))
    others = {}
    for i, e in enumerate(engines):
        o = args.other or (engines[(i + 1) % len(engines)] if len(engines) > 1 else None)
        others[e] = None if o == e or (o and o.startswith("8025") != e.startswith("8025")) else o
    from concurrent.futures import ThreadPoolExecutor

    def one(e):
        start = time.time()
        bad = test_engine(e, run, work, paks, others)
        print("%s  engine %s  (%.0f s)%s" % ("PASS" if not bad else "FAIL", e, time.time() - start,
                                           "" if not bad else "  " + ", ".join(bad)), flush=True)
        if not bad and not args.keep:
            shutil.rmtree(os.path.join(work, e), ignore_errors=True)
        return bad

    with ThreadPoolExecutor(1 if args.runner else args.jobs) as ex:
        results = list(ex.map(one, engines))
    n = sum(1 for r in results if r)
    print("%d of %d engines failed%s" % (n, len(engines), "  (work kept in %s)" % work if n or args.keep else ""))
    if not n and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if n else 0


if __name__ == "__main__":
    sys.exit(main())
