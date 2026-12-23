#!/usr/bin/env python3
"""Tests of the automatic test player on synthetic mods (--gameplay-test).

Usage: test/test_autoplay.py <romsetbor> [--engines 4153,7735] [--keep DIR]

Cases:
  dummies     only standing dummies (no walk speed, no attack): must FAIL
  hittable    one standing dummy that the player can hit: must FAIL
  bag         a punching bag first and an ordinary enemy further into the
              level: must PASS (because of the ordinary enemy)
  turret      an enemy that attacks without moving: must PASS
  walker      an ordinary enemy: must PASS
  modes       the first game mode is a tutorial, the second has the fight:
              must PASS after the player restarts with the next mode
Requires Pillow and ffmpeg (through make_test_mod.py).
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="\r\n") as f:
        f.write(text)


def sprite(path, color, arm=False):
    img = Image.new("P", (48, 64), 0)
    img.putpalette([255, 0, 255] + list(color) + [255, 255, 255] + [0] * 759)
    d = ImageDraw.Draw(img)
    d.rectangle([14, 8, 32, 62], fill=1)
    if arm:
        d.rectangle([30, 22, 47, 28], fill=2)
    img.save(path)


def model(d, name, kind, color, extra, anims):
    base = os.path.join(d, "chars", name)
    os.makedirs(base, exist_ok=True)
    sprite(os.path.join(base, "a.png"), color)
    sprite(os.path.join(base, "b.png"), color, arm=True)
    text = "name %s\ntype %s\nhealth 100\n%s\n" % (name, kind, extra)
    for anim, frame, body, hit, loop in anims:
        text += "anim %s\n loop %d\n delay 12\n offset 24 62\n" % (anim, loop)
        if body:
            text += " bbox 14 8 18 54\n"
        if hit:
            text += " attack 26 18 22 14 2\n"
        text += " frame data/chars/%s/%s.png\n" % (name, frame)
        if hit:
            text += " attack 0\n frame data/chars/%s/a.png\n" % name
    write(os.path.join(base, name + ".txt"), text)
    return "load %s data/chars/%s/%s.txt\n" % (name, name, name)


def level(d, name, enemy, count, x=260, panels=1, later=None):
    text = "panel data/bgs/logo.png\norder %s\ndirection right\n" % ("a" * panels)
    for i in range(count):
        text += "spawn %s\ncoords %d %d\nat 0\n\n" % (enemy, x + 40 * i, 165 + 14 * i)
    if later:
        text += "spawn %s\ncoords 400 185\nat 500\n\n" % later
    write(os.path.join(d, "levels", name + ".txt"), text)


def build(tmp, case):
    root = os.path.join(tmp, case)
    subprocess.run([sys.executable, os.path.join(HERE, "make_test_mod.py"), root, "--png", "--video-mode", "1"],
                   check=True)
    d = os.path.join(root, "data")
    for extra in ("select", "complete", "unlockbg", "hiscore"):
        shutil.copy(os.path.join(d, "bgs", "title.png"), os.path.join(d, "bgs", extra + ".png"))
    walk = [("idle", "a", True, False, 1), ("walk", "a", True, False, 1)]
    react = [("pain", "a", True, False, 0), ("fall", "a", False, False, 0),
             ("rise", "a", False, False, 0)]
    models = ""
    models += model(d, "hero", "player", (40, 120, 255), "speed 10",
                    walk + react + [("jump", "a", True, False, 0),
                                    ("attack1", "b", True, True, 0)])
    # The dummy has no body box, so the player cannot hit it by accident.
    models += model(d, "dummy", "enemy", (160, 160, 160), "speed 0\nnomove 1",
                    [("idle", "a", False, False, 1), ("pain", "a", False, False, 0)])
    # This one has a body box: the player's attacks land on it.
    models += model(d, "bag", "enemy", (200, 140, 90), "speed 0\nnomove 1\nhealth 100000",
                    [("idle", "a", True, False, 1), ("pain", "a", True, False, 0)])
    # Its body box is as wide as the screen, so it is certainly hit.
    with open(os.path.join(d, "chars", "bag", "bag.txt"), "r+", newline="") as f:
        text = f.read().replace("bbox 14 8 18 54", "bbox -300 0 600 62")
        f.seek(0)
        f.write(text)
    models += model(d, "turret", "enemy", (255, 120, 0), "speed 0\nnomove 1",
                    [("idle", "a", True, False, 1), ("attack1", "b", True, True, 0)] + react)
    models += model(d, "grunt", "enemy", (40, 200, 40), "speed 8",
                    walk + react + [("attack1", "b", True, True, 0)])
    write(os.path.join(d, "models.txt"), models)
    stage = "z 150 220\nfile data/levels/%s.txt\n"
    if case == "modes":
        level(d, "tutorial", "dummy", 1)
        level(d, "stage1", "grunt", 2)
        sets = "set Tutorial\n" + stage % "tutorial" + "\nset Story\n" + stage % "stage1"
    elif case in ("hittable", "bag"):
        level(d, "stage1", "bag", 4, x=150, panels=1 if case == "hittable" else 4,
              later=None if case == "hittable" else "grunt")
        sets = "set Story\n" + stage % "stage1"
    else:
        level(d, "stage1", {"dummies": "dummy", "turret": "turret", "walker": "grunt"}[case],
              5 if case == "dummies" else 2)
        sets = "set Story\n" + stage % "stage1"
    write(os.path.join(d, "levels.txt"), sets)
    pak = os.path.join(tmp, case + ".pak")
    subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"), root, pak], check=True)
    return pak


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("program")
    ap.add_argument("--engines", default="4153,7735")
    ap.add_argument("--keep")
    ap.add_argument("--cases", default="dummies,hittable,bag,turret,walker,modes")
    a = ap.parse_args()
    tmp = a.keep or tempfile.mkdtemp(prefix="autoplay-")
    os.makedirs(tmp, exist_ok=True)
    env = dict(os.environ, SDL_AUDIODRIVER="dummy")
    env.setdefault("SDL_VIDEODRIVER", "offscreen")
    failed = 0
    for case in a.cases.split(","):
        pak = build(tmp, case)
        for engine in a.engines.split(","):
            out = os.path.join(tmp, "%s-%s" % (case, engine))
            shutil.rmtree(out, ignore_errors=True)
            os.makedirs(out)
            result = os.path.join(out, "r.json")
            subprocess.run([os.path.abspath(a.program), "--engine", engine, "--save-dir", out,
                            "--gameplay-test", result,
                            "--gameplay-seconds", {"modes": "90", "bag": "60"}.get(case, "30"),
                            "--gameplay-stop-after-fight", "0", "--gameplay-exit", pak],
                           env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           timeout=240)
            try:
                with open(result) as f:
                    r = json.load(f)
            except (OSError, ValueError):
                r = {"tag": "no result", "real_fight": None, "failure": ""}
            ok = r["real_fight"] is (case not in ("dummies", "hittable"))
            if case in ("dummies", "hittable"):
                ok = ok and r.get("reached_level") is True
            failed += not ok
            print("%-4s %-8s %s: real_fight=%s %s %s" %
                  ("ok" if ok else "FAIL", case, engine, r["real_fight"],
                   r.get("stage", ""), r.get("failure", "")), flush=True)
    if not a.keep:
        shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
