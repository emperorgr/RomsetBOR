"""Shared by the program tests (Linux): a private X server, the program with
real keyboard input (xdotool) and virtual pads (sqpad_shim.c), and a small
synthetic game."""
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class Env:
    exe = None          # the program under test
    display = None
    xvfb = None
    shim = None
    shared = None
    mod = None          # packed synthetic game
    moddir = None


def setup(exe):
    Env.exe = os.path.abspath(exe)
    Env.shared = tempfile.mkdtemp(prefix="sqs_")
    for n in range(90, 200):
        if os.path.exists("/tmp/.X11-unix/X%d" % n) or os.path.exists("/tmp/.X%d-lock" % n):
            continue
        Env.display = ":%d" % n
        Env.xvfb = subprocess.Popen(["Xvfb", Env.display, "-screen", "0", "1024x768x24"],
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if Env.xvfb.poll() is not None or subprocess.run(
                    ["xdotool", "getmouselocation"], env=dict(os.environ, DISPLAY=Env.display),
                    capture_output=True).returncode == 0:
                break
            time.sleep(0.1)
        if Env.xvfb.poll() is None:
            break
    else:
        raise RuntimeError("no X server")
    Env.shim = os.path.join(Env.shared, "sqpad.so")
    cflags = subprocess.run(["sdl2-config", "--cflags"], capture_output=True, text=True, check=True).stdout.split()
    subprocess.run(["gcc", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-o", Env.shim,
                    os.path.join(ROOT, "test", "sqpad_shim.c"), *cflags, "-ldl"], check=True)
    Env.moddir = os.path.join(Env.shared, "mod")
    subprocess.run([sys.executable, os.path.join(ROOT, "test", "make_test_mod.py"), Env.moddir,
                    "--width", "320", "--height", "240"], check=True, capture_output=True)
    Env.mod = os.path.join(Env.shared, "mod.pak")
    subprocess.run([sys.executable, os.path.join(ROOT, "test", "pak_write.py"), Env.moddir, Env.mod],
                   check=True, capture_output=True)


def teardown():
    if Env.xvfb:
        Env.xvfb.kill()
        Env.xvfb.wait()
    if Env.shared:
        shutil.rmtree(Env.shared, True)


class Run:
    """One start of the program."""
    def __init__(self, case, args, exe=None, env=None):
        self.log_path = case.path("log%d.txt" % case.next_run())
        self.pad_path = self.log_path + ".pad"
        open(self.pad_path, "w").close()
        e = dict(os.environ, DISPLAY=Env.display, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="x11",
                 LD_PRELOAD=Env.shim, SQPAD_FILE=self.pad_path, SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="1")
        for name in ("ROMSET_STUDIO_LAUNCH", "ROMSETBOR_GAMEINFO_DIR", "ROMSETBOR_NETPLAY"):
            e.pop(name, None)
        e.update(env or {})
        self.env = e
        self.out = open(self.log_path, "w")
        self.p = subprocess.Popen([exe or Env.exe, *args], stdout=self.out, stderr=self.out, env=e,
                                  cwd=case.tmp)
        case.addCleanup(self.stop)

    def log(self):
        with open(self.log_path, errors="replace") as f:
            return f.read()

    def wait_for(self, text, timeout=60, count=1):
        end = time.time() + timeout
        while time.time() < end:
            if self.log().count(text) >= count:
                return True
            if self.p.poll() is not None:
                return self.log().count(text) >= count
            time.sleep(0.05)
        return False

    def xdo(self, *args):
        subprocess.run(["xdotool", *args], env=self.env, check=False,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def focus(self):
        self.xdo("search", "--sync", "--name", "RomsetBOR", "windowfocus", "--sync")

    def key(self, *names, pause=0.15):
        self.focus()
        for name in names:
            self.xdo("keydown", name)
            time.sleep(0.08)
            self.xdo("keyup", name)
            time.sleep(pause)

    def pad(self, *lines, pause=0.15):
        with open(self.pad_path, "a") as f:
            for line in lines:
                f.write(line + "\n")
        time.sleep(pause)

    def tap(self, button, slot=0):
        self.pad("btn %d %d 1" % (slot, button))
        self.pad("btn %d %d 0" % (slot, button))

    def shot(self, path):
        from PIL import ImageGrab
        ImageGrab.grab(xdisplay=Env.display).save(path)

    def alive(self):
        return self.p.poll() is None

    def stop(self):
        if self.p.poll() is None:
            self.p.kill()
        self.p.wait()
        self.out.close()


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="sq_")
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.runs = 0
        os.makedirs(self.path("save"))
        os.makedirs(self.path("app"))

    def next_run(self):
        self.runs += 1
        return self.runs

    def path(self, *p):
        return os.path.join(self.tmp, *p)

    def write(self, name, text):
        full = self.path(name)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8") as f:
            f.write(text)
        return full

    def read(self, name):
        try:
            with open(self.path(name), encoding="utf-8", errors="replace") as f:
                return f.read()
        except FileNotFoundError:
            return ""

    def game(self, name="Game.pak", folder="lib/Game", build=4456, source=None):
        """A pak whose folder has an OpenBorLog.txt naming `build`, so that
        detection picks that engine."""
        os.makedirs(self.path(folder), exist_ok=True)
        pak = self.path(folder, name)
        shutil.copy(source or Env.mod, pak)
        if build:
            self.write(folder + "/Logs/OpenBorLog.txt",
                       "OpenBoR v3.0 Build %d, Compile Date: Jan 1 2015\n" % build)
        return pak
