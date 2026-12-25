#!/usr/bin/env python3
"""data/video.txt folders and lists that the game does not have are ignored.

    python3 test/test_video_paths.py --exe ./romsetbor_full [--engines "3711 6391"]

"missing": scenes, backgrounds, levels and models name nothing in the pak; the
game must load and each line be logged. "present" (.pak and unpacked folder):
all four name files, written with other case and backslashes too; the defaults
are broken or absent, so the game only reaches a level if all four are obeyed.
Needs Pillow and ffmpeg.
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

# 6330-LNS is left out: these mods have no player model, which it refuses.
MAIN = "3711 4153 6330 6391 7555 7735 8025 8025_webm"
MISSING = ("levels levels2.txt", "models models2.txt",
           "scenes data/scenes2/", "backgrounds data/bgs2/")
PRESENT = ("levels LEVELS2.TXT", "models Models2.txt",
           "scenes data\\Scenes2\\", "backgrounds DATA/BGS2/")


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="\r\n") as f:
        f.write(text)


def add_lines(src, lines):
    with open(src + "/data/video.txt", "a", newline="\r\n") as f:
        f.write("".join(x + "\n" for x in lines))


def pack(src, pak):
    subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"), src, pak],
                   check=True, capture_output=True)
    return pak


def make_games(work, png):
    tag = "png" if png else "gif"
    es.make_mod(work, "base_" + tag, tag, png)
    base = os.path.join(work, "src_base_" + tag)

    missing = os.path.join(work, "missing_" + tag)
    shutil.copytree(base, missing)
    add_lines(missing, MISSING)

    present = os.path.join(work, "present_" + tag)
    shutil.copytree(base, present)
    d = present + "/data"
    os.rename(d + "/levels.txt", d + "/levels2.txt")
    os.rename(d + "/models.txt", d + "/models2.txt")
    write(d + "/levels.txt", "set Wrong\nfile data/levels/none.txt\nz 160 232\n")
    write(d + "/models.txt", "know hero data/chars/none.txt\nload hero\n")
    shutil.copytree(d + "/bgs", d + "/bgs2")
    for name in ("logo", "title", "titleb", "select"):
        os.remove("%s/bgs/%s.%s" % (d, name, tag))
    write(d + "/scenes2/logo.txt", "# empty scene\n")
    add_lines(present, PRESENT)

    games = [("missing", pack(missing, missing + ".pak"), 4),
             ("present-pak", pack(present, present + ".pak"), 0)]
    # unpacked folders are looked up on disk, where Linux needs the exact case
    folder = os.path.join(work, "folder_" + tag)
    shutil.copytree(present, folder)
    with open(folder + "/data/video.txt", newline="") as f:
        video = f.read()
    for other, exact in zip(PRESENT, ("levels levels2.txt", "models models2.txt",
                                      "scenes data/scenes2/", "backgrounds data/bgs2/")):
        video = video.replace(other, exact)
    with open(folder + "/data/video.txt", "w", newline="") as f:
        f.write(video)
    return games + [("present-folder", folder, 0)]


def run(exe, engine, game, work):
    shutil.rmtree(work, True)
    os.makedirs(work)
    result = work + "/gp.json"
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
    try:
        rc = subprocess.run([exe, game, "--engine", engine, "--skip-intro", "--auto-start",
                             "--gameplay-test", result, "--gameplay-seconds", "8",
                             "--gameplay-exit", "--save-dir", work + "/save",
                             "--video-driver", "sdl"],
                            env=env, capture_output=True, timeout=120).returncode
    except subprocess.TimeoutExpired:
        rc = -999
    log = "".join(open(f, errors="replace").read()
                  for f in glob.glob(work + "/save/OpenBOR/*/Logs/OpenBorLog.txt"))
    gp = json.load(open(result)) if os.path.exists(result) else {}
    return rc, log, gp


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--engines", default=MAIN)
    args = ap.parse_args()
    exe = os.path.abspath(args.exe)
    work = tempfile.mkdtemp(prefix="videopaths_")
    games = {png: make_games(work, png) for png in (False, True)}
    failed = 0
    for engine in args.engines.split():
        out = []
        for name, game, ignored in games[engine.startswith("8025")]:
            rc, log, gp = run(exe, engine, game, work + "/run")
            count = log.count("names nothing in this game, ignored.")
            ok = rc == 0 and gp.get("reached_level") and count == ignored
            failed += not ok
            out.append("%s=%s" % (name, "PASS" if ok else "FAIL (rc=%d level=%s ignored=%d: %s)"
                                  % (rc, gp.get("reached_level"), count, log[-300:])))
        print(engine, " ".join(out), flush=True)
    shutil.rmtree(work, True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
