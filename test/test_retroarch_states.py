#!/usr/bin/env python3
"""Save states of the core in a real RetroArch (Linux), driven through its
network commands on a virtual X display.

    python3 test/test_retroarch_states.py --core ./romsetbor_libretro.so --engine 6391

Needs retroarch, Xvfb, xdotool, Pillow and ffmpeg.

The test game logs every entity on every tick, so what happens after a load is
compared with what happened after the save, not judged by eye.
"""
import argparse
import glob
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from test_extra_states import make_mod  # noqa: E402

PORT = 55387


class RetroArch(object):
    def __init__(self, args, work, game, extra_cfg=None, info=True):
        self.args, self.work = args, work
        d = lambda n: os.path.join(work, n)
        for n in ("states", "saves", "system", "info", "config", "cores"):
            os.makedirs(d(n), exist_ok=True)
        # RetroArch only knows about cores (and their .info) in its cores folder
        core = shutil.copy(os.path.abspath(args.core), d("cores"))
        name = os.path.basename(core).replace(".so", ".info")
        if os.path.exists(os.path.join(d("info"), name)):
            os.remove(os.path.join(d("info"), name))
        if info:
            with open(os.path.join(ROOT, name)) as f:
                text = f.read()
            if info == "wrong":     # claims everything, to reach the core's own checks
                text = text.replace('savestate_features = "basic"',
                                    'savestate_features = "deterministic"')
            with open(os.path.join(d("info"), name), "w") as f:
                f.write(text)
        with open(d("options.cfg"), "w") as f:
            f.write('openbor_engine = "%s"\n' % args.engine)
        cfg = dict(video_driver="sdl2", audio_driver="null", input_driver="sdl2",
                   network_cmd_enable="true", network_cmd_port=str(PORT),
                   savestate_directory=d("states"), savefile_directory=d("saves"),
                   system_directory=d("system"), libretro_info_path=d("info"),
                   libretro_directory=d("cores"),
                   rgui_config_directory=d("config"), core_options_path=d("options.cfg"),
                   global_core_options="true", pause_nonactive="false",
                   config_save_on_exit="false", video_vsync="false", audio_sync="false",
                   fastforward_ratio="1.0", video_font_enable="true", menu_driver="rgui",
                   sort_savestates_enable="false", sort_savefiles_enable="false",
                   savestate_auto_index="false", savestate_thumbnail_enable="false",
                   core_info_cache_enable="false")
        cfg.update(extra_cfg or {})
        with open(d("retroarch.cfg"), "w") as f:
            f.writelines('%s = "%s"\n' % kv for kv in cfg.items())
        self.log_path = d("retroarch.log")
        self.log_file = open(self.log_path, "w")
        self.p = subprocess.Popen(["retroarch", "--config", d("retroarch.cfg"), "--verbose",
                                   "-L", core, game], stdout=self.log_file,
                                  stderr=subprocess.STDOUT)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    def command(self, text, wait=1.5):
        self.sock.sendto(text.encode(), ("127.0.0.1", PORT))
        time.sleep(wait)

    def log(self):
        return open(self.log_path, errors="replace").read()

    def ticks(self):
        """[(tick, entities)] in the order logged."""
        out = []
        for f in glob.glob(self.work + "/saves/OpenBOR/*/Logs/OpenBorLog.txt"):
            for block in re.split(r"^ENT ", open(f, errors="replace").read(), flags=re.M)[1:]:
                lines = block.split("\n")
                if len(lines) > 1 and lines[0].isdigit():
                    rows = [x.strip() for x in lines[1:] if x.startswith(("E ", "H "))]
                    out.append((int(lines[0]), tuple(rows)))
        return out

    def play_until_level(self, seconds=60):
        end = time.time() + seconds
        time.sleep(3)
        while time.time() < end and self.p.poll() is None:
            if len(self.ticks()) > 30:
                return True
            # "a" is attack on RetroArch's keyboard pad: it accepts the menus and,
            # unlike Start, does not pause the game if pressed once more in play
            subprocess.run("xdotool search --name RetroArch windowfocus 2>/dev/null; "
                           "xdotool keydown a sleep 0.15 keyup a", shell=True,
                           capture_output=True)
            time.sleep(1.0)
        return len(self.ticks()) > 30

    def quit(self):
        if self.p.poll() is None:
            self.command("QUIT", 0.5)
            self.command("QUIT", 0.5)
        try:
            self.p.wait(20)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()
        self.log_file.close()
        return self.p.returncode


def jumps(ticks):
    """Places where the tick counter does not simply go up by one."""
    return [(a[0], b[0]) for a, b in zip(ticks, ticks[1:]) if b[0] != a[0] + 1]


def compare(first, second):
    """Ticks present in both runs, and those among them that differ."""
    a = {}
    for n, e in first:
        a.setdefault(n, e)
    common = [n for n, _ in second if n in a]
    return len(common), [n for n, e in second if n in a and a[n] != e]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core", required=True)
    ap.add_argument("--engine", default="6391")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    work = tempfile.mkdtemp(prefix="ra_")
    png = args.engine.startswith("8025")
    game = make_mod(work, "A", "one\n", png)
    bad = []

    def check(name, ok, detail=""):
        print("%s  %s" % ("ok  " if ok else "FAIL", name), flush=True)
        if not ok:
            bad.append(name)
            print("      " + str(detail)[-1500:].replace("\n", "\n      "), flush=True)
        return ok

    def show(ra, pattern):
        for line in list(dict.fromkeys(ra.log().split("\n")))[:400]:
            if re.search(pattern, line, re.I):
                print("      | " + line.strip()[:170])

    # 1. save and load in one session
    ra = RetroArch(args, work, game)
    check("reaches a level", ra.play_until_level(), ra.log())
    ra.command("SAVE_STATE", 3)
    time.sleep(4)
    ra.command("LOAD_STATE", 6)
    first = ra.ticks()
    rc = ra.quit()
    log = ra.log()
    show(ra, r"Save states|State saved|State loaded|savestate|save state|load state|not loaded|not saved")
    state = glob.glob(work + "/states/**/*.state*", recursive=True)
    check("state file written", len(state) == 1, state)
    check("saved and loaded", "State saved" in log and "State loaded" in log, log)
    back = [j for j in jumps(first) if j[1] < j[0]]
    check("the game went back to the save", len(back) == 1, jumps(first))
    check("quits cleanly", rc == 0, (rc, log[-800:]))
    if state:
        print("      state file: %d bytes on disk" % os.path.getsize(state[0]))
    saved_at = back[0][1] - 1 if back else 0
    replay = []
    if back:
        i = next(i for i in range(1, len(first)) if first[i][0] < first[i - 1][0])
        common, differ = compare(first[:i], first[i:])
        check("same session: %d ticks after the load equal" % common,
              common >= 150 and not differ, (common, differ[:10]))
        replay = first[:i]

    # 2. a new RetroArch, loading while the new session is still starting
    ra = RetroArch(args, work, game)
    time.sleep(5)
    ra.command("LOAD_STATE", 8)
    second = ra.ticks()
    rc = ra.quit()
    show(ra, r"State loaded|not loaded")
    after = [t for t in second if t[0] > saved_at]
    common, differ = compare(replay, after)
    check("after restarting RetroArch: loads", "State loaded" in ra.log() and rc == 0, ra.log())
    check("after restarting RetroArch: %d ticks equal" % common, common >= 150 and not differ,
          (common, differ[:10], jumps(second)[:5]))

    # 3. the auto save state: loaded before the first frame
    auto = dict(savestate_auto_save="true", savestate_auto_load="true")
    ra = RetroArch(args, work, game, auto)
    check("auto state: reaches a level", ra.play_until_level(), ra.log())
    time.sleep(2)
    ra.quit()
    last = ra.ticks()[-1][0]
    ra = RetroArch(args, work, game, auto)
    time.sleep(8)
    resumed = ra.ticks()
    ra.quit()
    show(ra, r"State loaded|not loaded|auto")
    check("auto state: continues where it was left",
          bool(resumed) and abs(resumed[0][0] - last) <= 3, (last, resumed[:2], ra.log()[-800:]))

    # 4. rewind and run-ahead, as declared by the .info file
    ra = RetroArch(args, work, game, dict(rewind_enable="true", run_ahead_enabled="true",
                                          run_ahead_frames="1"))
    check("rewind/run-ahead on: still playable", ra.play_until_level(), ra.log())
    time.sleep(3)
    t = ra.ticks()
    ra.command("SAVE_STATE", 3)
    ra.command("LOAD_STATE", 3)
    rc = ra.quit()
    show(ra, r"rewind|run.?ahead|RomsetBOR: ")
    check("with the .info file: RetroArch turns them off, save and load work",
          "State saved" in ra.log() and "State loaded" in ra.log() and rc == 0
          # RetroArch also takes one state just before a load ("undo load state")
          and ra.log().count("State saved") == 2, ra.log()[-1500:])

    # 5. without the .info file, and with one that wrongly claims the core can do
    # it, so that the core's own refusals are what protects the game
    for info, label in ((False, "without .info"), ("wrong", "with a wrong .info")):
        for what, cfg in (("rewind, default buffer", dict(rewind_enable="true")),
                          ("rewind, 1 GB buffer", dict(rewind_enable="true",
                           rewind_buffer_size="1073741824")),
                          ("run-ahead", dict(run_ahead_enabled="true", run_ahead_frames="1")),
                          ("run-ahead, second instance", dict(run_ahead_enabled="true",
                           run_ahead_frames="1", run_ahead_secondary_instance="true"))):
            ra = RetroArch(args, work, game, cfg, info=info)
            ok = ra.play_until_level(90)
            time.sleep(3)
            n = len(ra.ticks())
            time.sleep(4)
            m = len(ra.ticks())
            alive = ra.p.poll() is None
            rc = ra.quit()
            log = ra.log()
            show(ra, r"rewind unavailable|run.?ahead\]|RomsetBOR: |second|rewind buffer|too small")
            print("      %s %s: %d game ticks in 4 s, %d states saved" %
                  (what, label, m - n, log.count("State saved")))
            check("%s %s: game keeps running, no crash" % (what, label),
                  # with a 1 GB buffer RetroArch itself spends long on each frame
                  # (it compares whole states), so only "not stuck" is asked
                  ok and alive and m - n > 30 and rc == 0 and log.count("State saved") <= 8,
                  (rc, n, m, log[-1500:]))

    print("%d checks failed" % len(bad) + ("  (work kept in %s)" % work if bad or args.keep else ""))
    if not bad and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
