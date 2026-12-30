#!/usr/bin/env python3
"""Unlimited ammo in every engine's in-game cheat menu, plus the direct flags.

    python3 test/test_cheat_ammo_menu.py --exe ./romsetbor [--engines 3711,8025]

Checks:
  * the source of all 9 engines has the in-game ammo menu entry and uses it;
  * --cheat-ammo and cheat_ammo=on in an INI file keep a player's weapon ammo
    at its starting value (unchanged behaviour);
  * without the cheat the same synthetic weapon mod drains ammo normally.
Needs Pillow (no ffmpeg: the test mod has images but no music).
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ENGINES = ["3711", "4153", "6330", "6330-LNS", "6391", "7555", "7735",
           "8025", "8025_webm"]
OLD_SOURCES = ["3711", "4153", "6330", "6330_lns", "6391"]
NEW_SOURCES = ["7555", "7735", "8025"]


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def check_sources():
    problems = []
    for e in OLD_SOURCES:
        c = read(os.path.join(ROOT, "engines", e, "openbor.c"))
        needles = ["Infinite Ammo On", "Infinite Ammo Off", "ammocheat"]
        if e in ("3711", "4153"):
            needles += ["ammocheat = 1", "ammocheat = 0"]
        else:
            needles += ["ammocheat = !ammocheat"]
        for needle in needles:
            if needle not in c:
                problems.append("%s/openbor.c missing %r" % (e, needle))
    for e in NEW_SOURCES:
        h = read(os.path.join(ROOT, "engines", e, "openbor.h"))
        c = read(os.path.join(ROOT, "engines", e, "openbor.c"))
        for needle in ("CHEAT_OPTIONS_AMMO_ACTIVE", "CHEAT_OPTIONS_AMMO_MENU"):
            if needle not in h:
                problems.append("%s/openbor.h missing %r" % (e, needle))
        if "CHEAT_OPTIONS_AMMO_MENU)" not in h:
            problems.append("%s/openbor.h CHEAT_OPTIONS_ALL_MENU misses ammo" % e)
        for needle in ('"ammo_active"', '"ammo_menu"', "Infinite Ammo:",
                       "fb_ammo_cheat_enabled()"):
            if needle not in c:
                problems.append("%s/openbor.c missing %r" % (e, needle))
    for e in OLD_SOURCES + NEW_SOURCES:
        c = read(os.path.join(ROOT, "engines", e, "openbor.c"))
        if "fb_ammo_cheat_enabled() && self" not in c:
            problems.append("%s/openbor.c never applies the ammo cheat" % e)
    common = read(os.path.join(ROOT, "common", "fb_cheats_impl.h"))
    for needle in ("fb_ammo_cheat_enabled", "CHEAT_OPTIONS_AMMO_ACTIVE",
                   "fb_cheat_ammo || ammocheat"):
        if needle not in common:
            problems.append("common/fb_cheats_impl.h missing %r" % needle)
    return problems


def font(path, color):
    img = Image.new("P", (128, 128), 0)
    pal = [0, 0, 0] * 256
    pal[3:6] = color
    img.putpalette(pal)
    dr = ImageDraw.Draw(img)
    dr.rectangle([0, 0, 6, 7], fill=1)
    f = ImageFont.load_default()
    for code in range(32, 127):
        dr.text(((code % 16) * 8, (code // 16) * 8 - 2), chr(code), fill=1, font=f)
    img.save(path, bits=8)


def sprite(path, color, size=(32, 48), icon=False):
    img = Image.new("RGB", size, color)
    dr = ImageDraw.Draw(img)
    if not icon:
        dr.rectangle([4, 4, size[0] - 5, size[1] - 5], fill=color)
        dr.rectangle([8, 10, 12, 14], fill=(255, 255, 255))
        dr.rectangle([20, 10, 24, 14], fill=(255, 255, 255))
    else:
        dr.rectangle([2, 2, size[0] - 3, size[1] - 3], fill=color)
    im = img.convert("P", palette=Image.ADAPTIVE, colors=16)
    im.putpalette((im.getpalette() + [0] * 768)[:768])
    im.save(path, bits=8)


def bg(path, size, color):
    img = Image.new("RGB", size, color)
    dr = ImageDraw.Draw(img)
    dr.rectangle([0, size[1] - 24, size[0] - 1, size[1] - 1],
                 fill=(80, 60, 40))
    im = img.convert("P", palette=Image.ADAPTIVE, colors=32)
    im.putpalette((im.getpalette() + [0] * 768)[:768])
    im.save(path, bits=8)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="\r\n") as f:
        f.write(text)


def make_mod(work, ext):
    root = os.path.join(work, "mod_" + ext)
    d = os.path.join(root, "data")
    for sub in ("chars/player", "chars/stance", "chars/gun", "chars/enemy",
                "bgs", "sprites"):
        os.makedirs(os.path.join(d, sub), exist_ok=True)
    make_image = lambda p, fn: (sprite(p, (40, 200, 80)) if fn == "player" else
                                sprite(p, (200, 180, 40)) if fn == "gun" else
                                sprite(p, (200, 40, 40)))
    make_image(os.path.join(d, "chars/player/idle." + ext), "player")
    make_image(os.path.join(d, "chars/gun/idle." + ext), "gun")
    make_image(os.path.join(d, "chars/enemy/idle." + ext), "enemy")
    sprite(os.path.join(d, "chars/player/icon." + ext), (40, 200, 80),
           (16, 16), icon=True)
    for name, color in (("bg", (30, 50, 90)), ("title", (50, 30, 90)),
                        ("titleb", (60, 35, 80)), ("select", (90, 50, 30)),
                        ("logo", (30, 80, 80)), ("loading", (20, 20, 20)),
                        ("hiscore", (70, 40, 60)), ("complete", (80, 60, 40)),
                        ("unlockbg", (40, 70, 70))):
        bg(os.path.join(d, "bgs", name + "." + ext), (480, 272), color)
    for i, color in enumerate(((255, 255, 255), (255, 220, 0),
                               (0, 220, 255), (255, 80, 80))):
        name = "font.%s" % ext if i == 0 else "font%d.%s" % (i + 1, ext)
        font(os.path.join(d, "sprites", name), color)
    write(os.path.join(d, "video.txt"), "video 1\n")

    frame = "data/chars/player/idle." + ext
    player = """name\tPlayer
health\t200
speed\t8
type\tplayer
weapons\tStance
weaploss\t3 3
shadow\t2
icon\tdata/chars/player/icon.{ext}

anim idle
\tloop\t1
\tdelay\t10
\toffset\t16 44
\tbbox\t4 4 24 40
\tframe\t{frame}

anim walk
\tloop\t1
\tdelay\t8
\toffset\t16 44
\tbbox\t4 4 24 40
\tframe\t{frame}

anim get
\tloop\t0
\tdelay\t4
\toffset\t16 44
\tframe\t{frame}

anim jump
\tloop\t0
\tdelay\t10
\toffset\t16 44
\tframe\t{frame}

anim jumpattack
\tloop\t0
\tdelay\t10
\toffset\t16 44
\tframe\t{frame}
\tattack\t10 10 24 24 4 0 0 0 0

anim attack1
\tloop\t0
\tdelay\t6
\tframe\t{frame}
\tshootframe\t1 0
\tattack\t10 10 24 24 4 0 0 0 0
\tframe\t{frame}

anim pain
\tloop\t0
\tdelay\t10
\toffset\t16 44
\tframe\t{frame}

anim fall
\tloop\t0
\tdelay\t10
\toffset\t16 44
\tframe\t{frame}

anim waiting
\tloop\t1
\tdelay\t10
\toffset\t16 44
\tframe\t{frame}

anim select
\tloop\t1
\tdelay\t10
\toffset\t16 44
\tframe\t{frame}
""".format(ext=ext, frame=frame)
    stance = player.replace("name\tPlayer", "name\tStance", 1)
    stance = stance.replace("weapons\tStance\n", "")
    write(os.path.join(d, "chars/player/player.txt"), player)
    write(os.path.join(d, "chars/stance/stance.txt"), stance)
    gun = """name\tGun
type\titem
subtype\tweapon
weapnum\t1
shootnum\t5
typeshot\t1
counter\t99
icon\tdata/chars/gun/idle.{ext}

anim idle
\tloop\t0
\tdelay\t1000
\toffset\t16 44
\tbbox\t4 4 24 40
\tframe\tdata/chars/gun/idle.{ext}
""".format(ext=ext)
    write(os.path.join(d, "chars/gun/gun.txt"), gun)
    enemy = """name\tEnemy
health\t9999
speed\t0
type\tenemy
shadow\t1
anim idle
\tloop\t1
\tdelay\t20
\toffset\t16 44
\tbbox\t4 4 24 40
\tframe\tdata/chars/enemy/idle.{ext}
anim walk
\tloop\t1
\tdelay\t20
\toffset\t16 44
\tbbox\t4 4 24 40
\tframe\tdata/chars/enemy/idle.{ext}
anim pain
\tloop\t0
\tdelay\t10
\toffset\t16 44
\tframe\tdata/chars/enemy/idle.{ext}
anim fall
\tloop\t0
\tdelay\t10
\toffset\t16 44
\tframe\tdata/chars/enemy/idle.{ext}
""".format(ext=ext)
    write(os.path.join(d, "chars/enemy/enemy.txt"), enemy)
    write(os.path.join(d, "models.txt"),
          "load\tPlayer\tdata/chars/player/player.txt\n"
          "load\tStance\tdata/chars/stance/stance.txt\n"
          "load\tGun\tdata/chars/gun/gun.txt\n"
          "load\tEnemy\tdata/chars/enemy/enemy.txt\n")
    lines = ["background data/bgs/bg." + ext,
             "panel data/bgs/bg." + ext + " none", "order a", "direction right"]
    for x in (30, 60, 90, 120):
        for z in range(105, 231, 20):
            lines += ["spawn Gun", "coords %d %d" % (x, z), "at 0", ""]
    lines += ["spawn Enemy", "coords 220 190", "at 0", ""]
    write(os.path.join(d, "levels/test.txt"), "\n".join(lines))
    write(os.path.join(d, "levels.txt"),
          "set Test\nlives 5\ncredits 5\nz 100 230\nfile data/levels/test.txt\n")
    return root


def hidden_si():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0
    return si


def run_ammo(exe, engine, mod, work, cheat_on, use_ini=False, seconds=5):
    os.makedirs(work, exist_ok=True)
    status = os.path.join(work, "status.jsonl")
    gp = os.path.join(work, "gameplay.json")
    args = [os.path.abspath(exe), "--engine", engine, "--save-dir", work,
            "--video-driver", "sdl", "--skip-intro", "--auto-start",
            "--start-as", "Player", "--gameplay-test", gp,
            "--gameplay-seconds", str(seconds), "--gameplay-exit",
            "--cheat-status", status]
    if cheat_on and use_ini:
        cfg = os.path.join(work, "romsetbor.ini")
        with open(cfg, "w") as f:
            f.write("cheat_ammo=on\n")
        args += ["--config", cfg]
    elif cheat_on:
        args.append("--cheat-ammo")
    args.append(mod)
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
    try:
        p = subprocess.run(args, env=env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           timeout=seconds + 35, startupinfo=hidden_si(),
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        rc = p.returncode
    except subprocess.TimeoutExpired:
        rc = -999
    ammo, cheat = [], None
    if os.path.isfile(status):
        for line in read(status).splitlines():
            try:
                obj = json.loads(line)
            except ValueError:
                continue
            if "ammo" in obj:
                ammo.append(obj["ammo"])
            if "cheat_ammo" in obj:
                cheat = obj["cheat_ammo"]
    data = {}
    if os.path.isfile(gp):
        try:
            with open(gp, encoding="utf-8-sig") as f:
                data = json.load(f)
        except ValueError:
            pass
    positive = [a for a in ammo if a and a[0] > 0]
    ok = (rc == 0 and data.get("tag") == "Gameplay OK" and bool(positive)
          and cheat == (1 if cheat_on else 0))
    if ok and cheat_on:
        ok = all(a[0] == positive[0][0] for a in positive) and positive[0][0] == 5
    if ok and not cheat_on:
        ok = any(a[0] < positive[0][0] for a in positive)
    return ok, rc, data.get("tag"), cheat, ammo


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--engines", default=",".join(ENGINES))
    ap.add_argument("--keep")
    args = ap.parse_args()
    work = args.keep or tempfile.mkdtemp(prefix="ammomenu_")
    os.makedirs(work, exist_ok=True)
    failed = 0
    problems = check_sources()
    if problems:
        failed += 1
        for p in problems:
            print("FAIL  source:", p)
    else:
        print("PASS  in-game Unlimited/Infinite Ammo menu in all 9 engine sources")
    mods = {"gif": make_mod(work, "gif"), "png": make_mod(work, "png")}
    engines = [x for x in args.engines.split(",") if x]
    for eng in engines:
        mod = mods["png" if eng.startswith("8025") else "gif"]
        for on in (True, False):
            save = os.path.join(work, "%s_%s" % (eng.replace("-", "_"),
                                                 "on" if on else "off"))
            ok, rc, tag, cheat, ammo = run_ammo(args.exe, eng, mod, save, on)
            print("%s  %-9s %-3s rc=%s tag=%s cheat_ammo=%s ammo=%s" %
                  ("PASS" if ok else "FAIL", eng, "on" if on else "off",
                   rc, tag, cheat, ammo[-3:]), flush=True)
            if not ok:
                failed += 1
        if eng in ("4153", "7735"):
            save = os.path.join(work, eng + "_ini_on")
            ok, rc, tag, cheat, ammo = run_ammo(
                args.exe, eng, mod, save, True, use_ini=True)
            print("%s  %-9s ini rc=%s tag=%s cheat_ammo=%s ammo=%s" %
                  ("PASS" if ok else "FAIL", eng, rc, tag, cheat, ammo[-3:]),
                  flush=True)
            if not ok:
                failed += 1
    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
