#!/usr/bin/env python3
"""Save states while WebM videos play (engine 8025_webm), through the libretro core.

  python3 test/test_webm_states.py --core ./romsetbor_libretro.so
  python3 test/test_webm_states.py --exe ./romsetbor          (standalone, Linux)

The videos show their frame number as black and white blocks and play a tone
that changes every second (webm_test_mod.py), so after a load the test reads
where each video really is. Needs Pillow, ffmpeg and a C compiler. Frames are
paced at 60 per second because the video decoders run in real time.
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

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import webm_test_mod as mod  # noqa: E402

FPS = 30            # of the test videos; the game runs at 60
failures = []


def check(name, ok, detail=""):
    print("%s  %s" % ("PASS" if ok else "FAIL", name), flush=True)
    if not ok:
        failures.append(name)
        print("      " + str(detail)[-1500:].replace("\n", "\n      "), flush=True)
    return ok


class Out(object):
    """The host's output: C lines split into blocks at every SAVE and LOAD."""

    def __init__(self, rc, text, log):
        self.rc, self.text, self.log = rc, text, log
        self.blocks = [[]]
        self.marks = []
        for line in text.split("\n"):
            f = line.split()
            if not f:
                continue
            if f[0] == "C":
                self.blocks[-1].append(tuple(int(x) for x in f[1:6]))  # counter a b zc n
            elif f[0] in ("SAVE", "LOAD"):
                self.marks.append((f[0], f[1]))
                self.blocks.append([])

    def clean(self):
        return self.rc == 0 and self.text.rstrip().endswith("END")

    def results(self):
        return [r for _, r in self.marks]


class Host(object):
    def __init__(self, args, work):
        self.args, self.work, self.n = args, work, 0
        self.win = bool(args.core and args.core.lower().endswith(".dll"))
        self.exe = os.path.join(work, "lrhost" + (".exe" if (args.runner or self.win) else ""))
        subprocess.run([args.cc, "-O2", "-I", os.path.join(ROOT, "deps", "libretro-common",
                        "include"), os.path.join(HERE, "lr_state_host.c"), "-o", self.exe]
                       + (["-static"] if self.win else ([] if args.runner else ["-ldl"])), check=True)

    def path(self, p):
        return "Z:" + p if self.args.runner else p

    def run(self, game, ops, press=960, engine="8025_webm"):
        self.n += 1
        save = os.path.join(self.work, "save_" + os.path.basename(game))
        os.makedirs(save, exist_ok=True)
        env = dict(os.environ, LRHOST_REALTIME="1", LRHOST_PRESS=str(press))
        cmd = ([self.args.runner] if self.args.runner else []) + [
            self.exe, self.path(os.path.abspath(self.args.core)), self.path(game),
            self.path(save), engine] + ops
        try:
            p = subprocess.run(cmd, env=env, capture_output=True, text=True, errors="replace",
                               timeout=400)
            out = Out(p.returncode, p.stdout, p.stderr)
        except subprocess.TimeoutExpired as e:
            out = Out(-99, "TIMEOUT (hang)", str(e))
        with open(os.path.join(self.work, "run%02d.log" % self.n), "w") as f:
            f.write(" ".join(cmd) + "\n" + out.text + "\n---\n" + out.log)
        return out


def codes(block, which):
    return [row[which] for row in block]


def resumes(name, after, ref, which=1, loop=0, settle=60, span=150):
    """The video picks up where it was saved: it never jumps back to the start,
    and once the decoder is running again it follows the reference run, at most
    a quarter of a second behind (the time it took to start)."""
    a, r = codes(after, which), codes(ref, which)
    saved = next((c for c in r if c >= 0), -1)
    first = next((c for c in a[:40] if c >= 0), None)
    ok = first is not None and saved >= 0
    if ok:
        diff = first - saved
        if loop:
            diff = (diff + loop // 2) % loop - loop // 2
        ok = -3 <= diff <= 8
    lag = []
    for k in range(settle, min(span, len(a), len(r))):
        if r[k] < 0:
            break
        if a[k] < 0:
            lag.append(999)
            continue
        d = r[k] - a[k]
        if loop:
            d = (d + loop // 2) % loop - loop // 2
        lag.append(d)
    ok = ok and len(lag) > 20 and min(lag) >= -3 and max(lag) <= 8
    check(name, ok, "saved %d first %s lag %s..%s over %d\nafter %s\nref   %s" % (
        saved, first, min(lag or [0]), max(lag or [0]), len(lag), a[:120:4], r[:120:4]))


def in_step(name, block, loop=0, need=0.8):
    """Sound and picture agree: the tone in each half second is the one that
    belongs to the frame number on screen."""
    good = total = 0
    seen = []
    for i in range(30, len(block) - 30, 30):
        w = block[i:i + 30]
        c = w[15][1]
        if c < 0 or any(row[1] < 0 for row in w):
            continue
        second = c // FPS
        if not 9 <= c % FPS <= 21:
            continue                    # the window spans a change of tone
        hz = sum(r[3] for r in w) / 2.0 / (sum(r[4] for r in w) / 44100.0)
        total += 1
        good += abs(hz - (400 + 150 * second)) < 70
        seen.append((c, int(hz)))
    check(name, total >= 2 and good >= need * total, "%d of %d: %s" % (good, total, seen))


class Standalone(object):
    """The standalone program with ROMSETBOR_STATE_TEST. A video frame is known
    by the hash of the picture: a first run that hashes every second game frame
    gives the order of the video's pictures."""

    def __init__(self, args, work):
        from test_extra_states import SHIM
        self.args, self.work, self.n = args, work, 0
        self.shim = os.path.join(work, "keys.so")
        with open(os.path.join(work, "keys.c"), "w") as f:
            f.write(SHIM)
        flags = subprocess.check_output(["sdl2-config", "--cflags"], text=True).split()
        subprocess.run(["gcc", "-shared", "-fPIC", "-o", self.shim,
                        os.path.join(work, "keys.c"), "-ldl"] + flags, check=True)

    def run(self, game, save, ops, keys=""):
        self.n += 1
        base = os.path.join(self.work, save)
        os.makedirs(base, exist_ok=True)
        env = dict(os.environ, ROMSETBOR_STATE_TEST=";".join(ops), SDL_AUDIODRIVER="dummy",
                   SDL_VIDEODRIVER="dummy", KEYS=keys, LD_PRELOAD=self.shim)
        cmd = ["setarch", platform.machine(), "-R", os.path.abspath(self.args.exe),
               "--save-dir", base, "--video-driver", "sdl", "--engine", "8025_webm", game]
        try:
            p = subprocess.run(cmd, env=env, capture_output=True, text=True, errors="replace",
                               timeout=300)
            rc, log = p.returncode, p.stdout + p.stderr
        except subprocess.TimeoutExpired:
            rc, log = -99, "TIMEOUT (hang)"
        with open(os.path.join(self.work, "sa%02d.log" % self.n), "w") as f:
            f.write(log)
        hashes = dict((int(a), b) for a, b in
                      re.findall(r"ROMBOR_STATE_HASH frame(\d+) .*?hash=([0-9a-f]+)", log))
        return rc, log, hashes


def standalone_tests(args, work):
    sa = Standalone(args, work)
    game = mod.build(work, "sa", intro="intro.webm",
                     level_videos=[("loop.webm", 1, 0, 0, 0, 0)],
                     files=[("intro.webm", 8, True, True), ("loop.webm", 3, True, True)])
    every = lambda a, b: ["%d:hash" % f for f in range(a, b, 2)]

    # the intro starts near game frame 360 here and lasts 480 game frames
    rc, log, ref = sa.run(game, "s1", every(10, 826) + ["500:save", "830:quit"])
    check("standalone: saved during the intro video", rc == 0 and "Saved state 1" in log, log[-900:])
    order = []
    for f in sorted(ref):
        if ref[f] not in order:
            order.append(ref[f])
    number = dict((h, i) for i, h in enumerate(order))
    saved = number.get(ref.get(500), -999)
    check("standalone: the save is well inside the video", 30 < saved < 150, saved)

    def follows(name, hashes, at, lo=60, hi=240, want=None):
        """From game frame `at` on, the pictures go on from video picture `want`."""
        want = saved if want is None else want
        lag = [want + k // 2 - number[hashes[at + k]] for k in range(lo, hi, 2)
               if hashes.get(at + k) in number]
        check(name, len(lag) > 0.8 * (hi - lo) / 2 and min(lag) >= -4 and max(lag) <= 9,
              "want %d, lag %s..%s of %d" % (want, min(lag or [0]), max(lag or [0]), len(lag)))

    rc, log, h = sa.run(game, "s1", every(40, 320) + ["40:load", "320:quit"])
    check("standalone: a new process loads it", rc == 0 and "Loaded state 1" in log, log[-900:])
    follows("standalone: new process, the video continues from the save", h, 40)

    rc, log, h = sa.run(game, "s2", every(340, 900) + ["500:save", "650:load", "900:quit"])
    check("standalone: save and load in one process", rc == 0 and "Loaded state 1" in log,
          log[-900:])
    follows("standalone: the video goes on after saving", h, 500, 20, 140)
    follows("standalone: same process, the video continues from the save", h, 650)

    def pictures(hashes, a, b):
        return [number[hashes[f]] for f in range(a, b, 2) if hashes.get(f) in number]

    rc, log, h = sa.run(game, "s3", every(340, 1100) + [
        "10:rewind_on", "550:rewind_hold_on", "580:rewind_hold_off", "1100:quit"])
    after = pictures(h, 590, 1090)
    check("standalone: rewind from inside a video goes to before it, and the video plays again",
          rc == 0 and len(after) > 80 and min(after[:20]) < 60 and max(after) > min(after) + 100,
          "rc=%d %s %s" % (rc, after[:20], after[-5:]))

    rc, log, h = sa.run(game, "s4", every(340, 1500) + [
        "10:rewind_on", "900:rewind_hold_on", "960:rewind_hold_off", "1500:quit"])
    again = pictures(h, 960, 1500)
    check("standalone: rewind across the end of a video plays it again",
          rc == 0 and len(again) > 80 and max(again) > min(again) + 80,
          "rc=%d %d %s %s" % (rc, len(again), again[:5], again[-5:]))

    keys = ",".join(str(f) for f in range(100, 1260, 60))
    rc, log, h = sa.run(game, "s5", ["10:rewind_on", "1600:hash", "1700:save", "1710:hash",
                                     "1740:hash", "1900:load", "1910:hash", "1940:hash",
                                     "2000:rewind_hold_on", "2060:rewind_hold_off",
                                     "2100:hash", "2130:hash", "2160:quit"], keys)
    check("standalone: save and load over a looping level video, rewind does not hang",
          rc == 0 and "Saved state 1" in log and "Loaded state 1" in log
          and len(set(h.values())) >= 4 and h.get(2100) != h.get(2130), log[-900:] + str(h))
    rc, log, h = sa.run(game, "s5", every(1000, 1100) + ["990:load", "1100:quit"])
    check("standalone: a new process loads the level state, and the video moves",
          rc == 0 and "Loaded state 1" in log and len(set(h.values())) > 20, log[-900:])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core")
    ap.add_argument("--exe")
    ap.add_argument("--cc", default="gcc")
    ap.add_argument("--runner", help="program that runs the host, e.g. wine")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    if not args.core and not args.exe:
        ap.error("give --core and/or --exe")
    work = tempfile.mkdtemp(prefix="webmstates_")
    if args.exe:
        standalone_tests(args, work)
    if args.core:
        core_tests(args, work)
    print("\n%d failure(s)%s" % (len(failures), "  (work kept in %s)" % work
                                 if failures or args.keep else ""))
    if not failures and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failures else 0


def core_tests(args, work):
    host = Host(args, work)

    level = [("loop.webm", 1, 0, 0, 0, 0), ("small.webm", 1, 240, 130, 240, 136)]
    level_files = [("loop.webm", 3, True, True), ("small.webm", 2.5, False, True)]
    main_game = mod.build(work, "main", intro="intro.webm", level_videos=level,
                          files=[("intro.webm", 8, True, True)] + level_files)
    st = lambda n: host.path(os.path.join(work, n))

    # --- full-screen intro video (frames about 100 to 580) -------------------
    ref = host.run(main_game, ["code=250", "save=" + st("intro.st"), "code=170",
                               "load=" + st("intro.st"), "code=170"])
    ok = ref.clean() and ref.results() == ["ok", "ok"]
    check("intro: saved and loaded during the video", ok, ref.text[-600:] + ref.log[-600:])
    if ok:
        after_save, after_load = ref.blocks[1], ref.blocks[2]
        in_step("intro: sound in step before", ref.blocks[0])
        in_step("intro: the running game goes on in step after saving", after_save)
        resumes("intro: after loading, the video continues from the save", after_load, after_save)
        in_step("intro: sound in step after loading", after_load)
        p = host.run(main_game, ["code=40", "load=" + st("intro.st"), "code=170"])
        check("intro: a new process loads it before the video has started",
              p.clean() and p.results() == ["ok"], p.text[-600:] + p.log[-600:])
        if p.clean() and len(p.blocks) > 1:
            resumes("intro: new process continues from the save", p.blocks[1], after_save)
            in_step("intro: new process, sound in step", p.blocks[1])
        p = host.run(main_game, ["run=640", "load=" + st("intro.st"), "code=170"])
        check("menu (no video) -> intro state loads", p.clean() and p.results() == ["ok"],
              p.text[-600:])
        if p.clean() and len(p.blocks) > 1:
            resumes("menu -> intro video continues", p.blocks[1], after_save)

    # --- two looping videos in the level (from about frame 1075) --------------
    ref = host.run(main_game, ["run=640", "save=" + st("menu.st"), "run=640",
                               "code=40", "save=" + st("level.st"), "code=170",
                               "load=" + st("level.st"), "code=170",
                               "load=" + st("menu.st"), "code=60",
                               "load=" + st("intro.st"), "code=170",
                               "load=" + st("level.st"), "code=170"])
    ok = ref.clean() and ref.results() == ["ok"] * 6
    check("level: saved and loaded with two looping videos, and across moments", ok,
          "%s %s" % (ref.marks, ref.log[-800:]))
    if ok:
        b = ref.blocks
        before, after_save, after_load = b[1], b[2], b[3]
        check("level: both videos are on screen", sum(c >= 0 for c in codes(before, 1)) > 30
              and sum(c >= 0 for c in codes(before, 2)) > 30, before[:10])
        for which, loop, label in ((1, 90, "first"), (2, 75, "second")):
            resumes("level: %s video continues after loading" % label, after_load, after_save,
                    which, loop)
        in_step("level: sound in step after loading", after_load, need=0.6)
        check("level -> menu: no video left over after loading",
              all(c < 0 for c in codes(b[4], 1)[5:]) and all(c < 0 for c in codes(b[4], 2)[5:]),
              b[4][:20])
        check("level -> intro state: the intro is back",
              sum(c >= 0 for c in codes(b[5], 1)) > 100 and all(c < 0 for c in codes(b[5], 2)),
              b[5][:20])
        for which, loop, label in ((1, 90, "first"), (2, 75, "second")):
            resumes("intro -> level: %s video continues" % label, b[6], after_save, which, loop)
    p = host.run(main_game, ["run=30", "load=" + st("level.st"), "code=170"])
    check("level: a new process loads it", p.clean() and p.results() == ["ok"],
          p.text[-600:] + p.log[-600:])
    if p.clean() and ok:
        for which, loop, label in ((1, 90, "first"), (2, 75, "second")):
            resumes("level: new process, %s video continues" % label, p.blocks[1],
                    after_save, which, loop)

    # --- many saves and loads while videos open, play and close ---------------
    p = host.run(main_game, ["run=90", "rounds=45", "run=480", "rounds=25", "code=120"])
    text = [l for l in p.text.split("\n") if l.startswith("ROUNDS")]
    check("70 save/load rounds over intro, menu and level: no hang, no failure",
          p.clean() and len(text) == 2 and all("failed=0" in l for l in text),
          "%s %s" % (text, p.log[-800:]))
    if p.clean():
        check("videos still play after them", len(set(codes(p.blocks[-1], 1))) > 20,
              p.blocks[-1][:30])

    # --- shutting down with a decoder waiting to start or running -------------
    p = host.run(main_game, ["run=200", "load=" + st("level.st"), "unload",
                             "open=" + host.path(main_game), "run=1250",
                             "save=" + st("x.st"), "unload",
                             "open=" + host.path(main_game), "run=300", "load=" + st("intro.st"),
                             "run=2"])
    check("unload right after a load or save, and load the game again: no hang",
          p.clean() and p.results() == ["ok"] * 3, p.text[-800:] + p.log[-800:])

    # --- a skippable video: press Start during it -----------------------------
    skip = mod.build(work, "skip", intro="intro.webm", noskip=0,
                     files=[("intro.webm", 8, True, True)])
    ref = host.run(skip, ["code=140", "save=" + st("skip.st"), "code=120",
                          "load=" + st("skip.st"), "code=120",
                          "save=" + st("skipped.st"), "code=20",
                          "load=" + st("skipped.st"), "code=60"])
    ok = ref.clean() and ref.results() == ["ok"] * 4
    check("skip: saves and loads around a skipped video", ok, ref.text[-600:] + ref.log[-600:])
    if ok:
        b = ref.blocks
        check("skip: the video was playing when saved", b[0][-1][1] >= 0, b[0][-5:])
        check("skip: Start still ends it after loading",
              all(c < 0 for c in codes(b[1], 1)[80:]) and all(c < 0 for c in codes(b[2], 1)[80:]),
              codes(b[2], 1))
        check("skip: a state saved after the skip has no video", all(
            c < 0 for c in codes(b[4], 1)[5:]), codes(b[4], 1)[:20])

    # --- a video the pak does not have ----------------------------------------
    gone = mod.build(work, "gone", intro="nothere.webm")
    p = host.run(gone, ["run=120", "save=" + st("gone.st"), "run=60", "load=" + st("gone.st"),
                        "code=120"])
    check("missing video: the game goes on, saving and loading work",
          p.clean() and p.results() == ["ok", "ok"], p.text[-600:] + p.log[-600:])

    # --- a video without a seek index -----------------------------------------
    nocue = mod.build(work, "nocue", intro="intro.webm",
                      files=[("intro.webm", 8, True, False)])
    ref = host.run(nocue, ["code=350", "save=" + st("nocue.st"), "code=110",
                           "load=" + st("nocue.st"), "code=110"])
    ok = ref.clean() and ref.results() == ["ok", "ok"]
    check("no seek index: saved and loaded", ok, ref.text[-600:] + ref.log[-600:])
    if ok:
        resumes("no seek index: continues from the save", ref.blocks[2], ref.blocks[1], span=110)

    # --- a video without sound, the game's music going on ----------------------
    silent = mod.build(work, "silent", intro="intro.webm",
                       files=[("intro.webm", 8, False, True)])
    ref = host.run(silent, ["code=250", "save=" + st("silent.st"), "code=150",
                            "load=" + st("silent.st"), "code=150"])
    ok = ref.clean() and ref.results() == ["ok", "ok"]
    check("silent video: saved and loaded", ok, ref.text[-600:] + ref.log[-600:])
    if ok:
        resumes("silent video: continues from the save", ref.blocks[2], ref.blocks[1])


if __name__ == "__main__":
    sys.exit(main())
