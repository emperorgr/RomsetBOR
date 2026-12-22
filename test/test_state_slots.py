#!/usr/bin/env python3
"""Per-game save-state slots, older shared slots, safe writes, rewind notice.

    python3 test/test_state_slots.py --exe ./romsetbor [--full ./romsetbor_full]

Linux only for the restart cases (runs the program under `setarch -R`).
Needs Pillow and ffmpeg (for the synthetic mods).
"""
import argparse
import glob
import hashlib
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
failures = []


def check(name, ok, log=""):
    print("%s  %s" % ("PASS" if ok else "FAIL", name), flush=True)
    if not ok:
        failures.append(name)
        print(log[-2000:])


def read(path):
    with open(path, "rb") as f:
        return f.read()


def stamp(path):
    return hashlib.sha1(read(path)).hexdigest(), os.stat(path).st_mtime_ns


RUNNER = []                     # e.g. ["wine"] for a Windows build


class Run:
    def __init__(self, exe, work):
        self.exe, self.work = os.path.abspath(exe), work

    def __call__(self, pak, ops, engine="7735", save="save"):
        base = os.path.join(self.work, save)
        os.makedirs(base, exist_ok=True)
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
                   ROMSETBOR_STATE_TEST=ops)
        cmd = [self.exe, "--save-dir", base, "--video-driver", "sdl", "--engine", engine, pak]
        if RUNNER:
            cmd = RUNNER + cmd
        elif platform.system() == "Linux":
            cmd = ["setarch", platform.machine(), "-R"] + cmd
        p = subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                           env=env, timeout=300)
        return p.returncode, p.stdout + p.stderr

    def saves(self, engine="7735", save="save"):
        return os.path.join(self.work, save, "OpenBOR", engine.split("_")[0], "Saves")

    def states(self, engine="7735", save="save"):
        return sorted(glob.glob(os.path.join(self.saves(engine, save), "states", "*", "*.rbst")))


def make_mod(work, name, extra, png=False):
    src = os.path.join(work, "src_" + name)
    subprocess.run([sys.executable, os.path.join(HERE, "make_test_mod.py"), src,
                    "--video-mode", "1"] + (["--png"] if png else []), check=True,
                   capture_output=True)
    with open(os.path.join(src, "data", "extra.txt"), "w") as f:
        f.write(extra)
    pak = os.path.join(work, name + ".pak")
    subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"), src, pak],
                   check=True, capture_output=True)
    return src, pak


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--full", help="accepted for compatibility; not used")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--runner", help="program that runs the exe, e.g. wine")
    args = ap.parse_args()
    RUNNER[:] = args.runner.split() if args.runner else []
    work = tempfile.mkdtemp(prefix="slots_")
    run = Run(args.exe, work)
    save = "200:save;230:quit"
    load = "200:load;230:quit"

    src_a, a = make_mod(work, "Game A", "version one\n")
    _, b = make_mod(work, "Game B", "another game, another size\n")

    rc, log = run(a, save)
    check("save game A", rc == 0 and "Saved state 1" in log and len(run.states()) == 1, log)
    file_a = run.states()[0]
    check("folder is named after the game",
          os.path.basename(os.path.dirname(file_a)).startswith("Game A-"), file_a)
    before = stamp(file_a)
    rc, log = run(b, save)
    check("save game B", "Saved state 1" in log and len(run.states()) == 2, log)
    check("game B did not touch game A's slot", stamp(file_a) == before)
    rc, log = run(a, load)
    check("game A loads after B saved (new process)", "Loaded state 1" in log and rc == 0, log)
    rc, log = run(b, load)
    check("game B loads its own", "Loaded state 1" in log and rc == 0, log)

    renamed = os.path.join(work, "Renamed (v2).pak")
    shutil.copy(a, renamed)
    rc, log = run(renamed, load)
    check("a renamed pak keeps its slots", "Loaded state 1" in log and len(run.states()) == 2, log)

    # same names and sizes, different bytes: same directory table, other game
    patched = os.path.join(work, "Patched.pak")
    data = read(a)
    assert data.count(b"version one") == 1
    with open(patched, "wb") as f:
        f.write(data.replace(b"version one", b"version two"))
    rc, log = run(patched, load)
    check("a same-size patch does not load the other version", "Loaded state" not in log, log)
    rc, log = run(patched, save)
    check("a same-size patch gets its own slots",
          "Saved state 1" in log and len(run.states()) == 3 and stamp(file_a) == before, log)
    rc, log = run(a, load)
    check("the original still loads afterwards", "Loaded state 1" in log, log)

    # a failed write must keep the previous file (a folder where the temporary
    # file goes makes the write fail)
    os.mkdir(file_a + ".tmp")
    rc, log = run(a, save)
    check("a failed save keeps the previous one",
          "Save state 1 failed" in log and stamp(file_a) == before, log)
    os.rmdir(file_a + ".tmp")
    rc, log = run(a, save)
    check("saving works again", "Saved state 1" in log and stamp(file_a) != before, log)

    # --- shared slot of older releases ----------------------------------
    legacy_dir = run.saves(save="old")
    os.makedirs(legacy_dir)
    legacy = os.path.join(legacy_dir, "state_slot_01.rbst")
    shutil.copy(file_a, legacy)
    old = stamp(legacy)
    rc, log = run(b, load, save="old")
    check("another game's old state is not loaded",
          "Loaded state" not in log and not run.states(save="old") and stamp(legacy) == old, log)
    rc, log = run(b, save, save="old")
    check("another game's old state does not block saving",
          "Saved state 1" in log and stamp(legacy) == old, log)
    rc, log = run(a, load, save="old")
    check("the old state is offered by copying it",
          "copied the earlier save state" in log and "Loaded state 1" in log, log)
    check("the old file is left as it was", stamp(legacy) == old)
    mine = [p for p in run.states(save="old") if "Game A-" in p]
    check("the copy is in the game's own folder", len(mine) == 1 and read(mine[0]) == read(legacy))
    rc, log = run(a, save, save="old")
    check("saving after the copy leaves the old file", "Saved state 1" in log and stamp(legacy) == old, log)
    rc, log = run(a, load, save="old")
    check("a filled slot is not overwritten by the old file",
          "copied the earlier" not in log and "Loaded state 1" in log, log)

    # --- 8025 and 8025_webm share a folder -------------------------------
    _, p = make_mod(work, "Png Game", "x\n", png=True)
    rc, log = run(p, save, engine="8025", save="w")
    check("save on 8025", "Saved state 1" in log, log)
    f8025 = run.states("8025", "w")[0]
    s8025 = stamp(f8025)
    rc, log = run(p, load, engine="8025_webm", save="w")
    check("8025_webm does not see the 8025 slot", "Loaded state" not in log, log)
    rc, log = run(p, save, engine="8025_webm", save="w")
    check("8025_webm saves beside it",
          "Saved state 1" in log and len(run.states("8025", "w")) == 2 and stamp(f8025) == s8025, log)
    rc, log = run(p, load, engine="8025", save="w")
    check("8025 still loads its own", "Loaded state 1" in log, log)
    shared = os.path.join(run.saves("8025", "w2"), "state_slot_01.rbst")
    os.makedirs(os.path.dirname(shared))
    shutil.copy(f8025, shared)
    rc, log = run(p, load, engine="8025_webm", save="w2")
    check("an old 8025 file is not offered to 8025_webm",
          "Loaded state" not in log and "copied the earlier" not in log, log)
    rc, log = run(p, load, engine="8025", save="w2")
    check("an old 8025 file is offered to 8025", "Loaded state 1" in log, log)

    # --- folder and ZIP games (keyed by path) -----------------------------
    folder = os.path.join(work, "Folder Game")
    shutil.copytree(src_a, folder)
    rc, log = run(folder, save, save="f")
    check("folder game saves", "Saved state 1" in log and len(run.states(save="f")) == 1, log)
    rc, log = run(folder, load, save="f")
    check("folder game loads after a restart", "Loaded state 1" in log, log)
    moved = os.path.join(work, "Folder Game moved")
    os.rename(folder, moved)
    rc, log = run(moved, load, save="f")
    check("a moved folder game starts with empty slots",
          rc == 0 and "Loaded state" not in log and len(run.states(save="f")) == 1, log)
    z = os.path.join(work, "Zipped.zip")
    with zipfile.ZipFile(z, "w") as zf:
        zf.write(a, "Game.pak")
    rc, log = run(z, save, save="z")
    check("zipped game saves", "Saved state 1" in log, log)
    rc, log = run(z, load, save="z")
    check("zipped game loads after a restart", "Loaded state 1" in log, log)
    z2 = os.path.join(work, "Zipped renamed.zip")
    os.rename(z, z2)
    rc, log = run(z2, load, save="z")
    check("a renamed ZIP is offered its state", "Loaded state 1" in log, log)

    # (every build has save states, so there is no engine left to try the
    # "rewind is not available" message on; --full is accepted and ignored)

    if args.keep:
        print("kept:", work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
