#!/usr/bin/env python3
"""6330-LNS loads the synthetic gameplay-test mod without crashing.

    python3 test/test_6330_lns_synthetic.py --exe ./romsetbor [--real-pak game.pak]

The synthetic mod has player models with idle/walk/attack animations but no
LNS "select"/"waiting" animation. Quick loading them used to leave the model
with no animations at all, so the select-screen entity crashed with an access
violation (0xC0000005) in check_edge/check_gravity on its first update. The
engine must load such a model in full, accept Start on the select screen in the
automated test player and reach real gameplay.

With --real-pak, also runs a real Final Fight LNS .pak (read-only, temporary
save folder) to make sure the LNS path still loads and reaches gameplay.
Requires Pillow and ffmpeg (for the synthetic mod, like test_extra_states.py).
"""
import argparse
import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import test_extra_states as es  # noqa: E402


def hidden_si():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0
    return si


def run_gp(exe, engine, game, work, seconds=12, timeout=None):
    os.makedirs(work, exist_ok=True)
    result = os.path.join(work, "gameplay.json")
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
    cmd = [os.path.abspath(exe), "--engine", engine, "--save-dir", work,
           "--video-driver", "sdl", "--gameplay-test", result,
           "--gameplay-seconds", str(seconds), "--gameplay-exit", game]
    timed_out = False
    try:
        p = subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           timeout=timeout or (seconds + 40), startupinfo=hidden_si(),
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        rc, out = p.returncode, p.stdout.decode("utf-8", "replace")
    except subprocess.TimeoutExpired as e:
        timed_out = True
        rc = -999
        out = (e.stdout or b"").decode("utf-8", "replace")
    data = {}
    if os.path.isfile(result):
        try:
            with open(result, encoding="utf-8-sig") as f:
                data = json.load(f)
        except ValueError:
            pass
    logs = []
    for f in glob.glob(os.path.join(work, "**", "OpenBorLog.txt"), recursive=True):
        try:
            logs.append(open(f, errors="replace").read())
        except OSError:
            pass
    return rc, timed_out, data, out, "".join(logs)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--real-pak")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()

    work = tempfile.mkdtemp(prefix="lns6330_")
    failed = 0
    try:
        # No select/waiting animation in the model: the original crash.
        game = es.make_mod(work, "A", "one\n", False)
        save = os.path.join(work, "save_plain")
        rc, timed_out, data, out, log = run_gp(args.exe, "6330-LNS", game, save)
        ok = (rc == 0 and not timed_out and data.get("tag") == "Gameplay OK"
              and data.get("crash") is False and data.get("reached_level") is True)
        print("%s  6330-LNS synthetic mod without select animation: rc=%s tag=%s crash=%s" %
              ("PASS" if ok else "FAIL", rc, data.get("tag"), data.get("crash")), flush=True)
        if not ok:
            failed += 1
            print(out[-1500:], log[-1500:])
            for f in glob.glob(os.path.join(save, "**", "OpenBorLog.txt"), recursive=True):
                print(f, open(f, errors="replace").read()[-1000:])

        # A model that does have the LNS animations still uses quick loading.
        src = os.path.join(work, "src_A")
        src_lns = os.path.join(work, "src_lns")
        shutil.copytree(src, src_lns)
        hero = os.path.join(src_lns, "data", "chars", "hero", "hero.txt")
        with open(hero, "a", newline="\r\n") as f:
            f.write("\nanim waiting\n\tloop 1\n\tdelay 10\n\toffset 16 47\n"
                    "\tframe data/chars/hero/a.gif\n")
            f.write("\nanim select\n\tloop 1\n\tdelay 10\n\toffset 16 47\n"
                    "\tframe data/chars/hero/a.gif\n")
        lns_game = os.path.join(work, "lns_select.pak")
        subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"),
                        src_lns, lns_game], check=True, stdout=subprocess.DEVNULL)
        save2 = os.path.join(work, "save_lns")
        rc, timed_out, data, out, log = run_gp(args.exe, "6330-LNS", lns_game, save2)
        ok = rc == 0 and not timed_out and data.get("tag") == "Gameplay OK"
        print("%s  6330-LNS synthetic mod with select/waiting animations: rc=%s tag=%s" %
              ("PASS" if ok else "FAIL", rc, data.get("tag")), flush=True)
        if not ok:
            failed += 1
            print(out[-1500:], log[-1500:])

        if args.real_pak:
            save3 = os.path.join(work, "save_real")
            rc, timed_out, data, out, log = run_gp(
                args.exe, "6330-LNS", args.real_pak, save3, seconds=15, timeout=240)
            ok = (rc == 0 and not timed_out and data.get("tag") == "Gameplay OK"
                  and data.get("load_ok") is True)
            print("%s  6330-LNS real pak %s: rc=%s tag=%s" %
                  ("PASS" if ok else "FAIL", os.path.basename(args.real_pak), rc,
                   data.get("tag")), flush=True)
            if not ok:
                failed += 1
                print(out[-1500:], log[-1500:])
    finally:
        if not args.keep:
            shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
