#!/usr/bin/env python3
"""Self-update integration tests for RomsetBOR.

Starts a local fake GitHub HTTP server and runs the real built binaries
(romsetbor.exe + romsetbor-updater.exe) against temporary target folders.
Covers: config option preservation, happy path (check, install/swap, backup,
rollback), SHA-256 mismatch, missing hash, helper PID wait, Studio-launch
hidden/disabled.

Usage:
  python test/test_self_update.py --exe romsetbor.exe --helper romsetbor-updater.exe \\
      --log-dir <temp-dir>/romsetbor_selfupdate
"""

import argparse
import ctypes
import hashlib
import http.server
import io
import json
import os
import shutil
import subprocess
import sys
import threading
import time
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ASSET_NAME = "romsetbor-windows-x86_64.zip"

# Asset lists of published releases, taken from their release notes.
BETA6_ASSETS = [
    "RomsetBOR-1.0-beta6-win64.zip",
    "romsetbor-1.0-beta6-linux-x64.tar.gz",
    "romsetbor-1.0-beta6-linux-arm64.tar.gz",
    "romsetbor-1.0-beta6-macos-x64.zip",
    "romsetbor-1.0-beta6-libretro-linux-x64.zip",
    "romsetbor-1.0-beta6-libretro-linux-arm64.zip",
    "romsetbor-1.0-beta6-libretro-macos-x64.zip",
    "romsetbor-1.0-beta6-libretro-android-arm64.zip",
    "romsetbor-1.0-beta6-libretro-windows-x64.zip",
]
BETA4_ASSETS = [n.replace("beta6", "beta4") for n in BETA6_ASSETS] + [
    "romsetbor-1.0-beta4-macos-arm64.zip",
    "romsetbor-1.0-beta4-libretro-macos-arm64.zip",
]


BETA7_ASSETS = [n.replace("beta6", "beta9") for n in BETA6_ASSETS]


def asset_pick_cases():
    """(label, asset names, expected pick or None), each in several orders."""
    win = BETA6_ASSETS[0]
    lr = "romsetbor-1.0-beta6-libretro-windows-x64.zip"
    other = "romsetbor-1.0-beta6-windows-x64.zip"
    lists = [
        ("beta9_alias", BETA7_ASSETS + [ASSET_NAME], ASSET_NAME),
        ("beta9_no_alias", BETA7_ASSETS, BETA7_ASSETS[0]),
        ("beta6_alias", BETA6_ASSETS + [ASSET_NAME], ASSET_NAME),
        ("beta6_no_alias", BETA6_ASSETS, win),
        ("only_libretro", [lr], None),
        ("no_windows_standalone", BETA6_ASSETS[1:], None),
        ("beta4_no_alias", BETA4_ASSETS, "RomsetBOR-1.0-beta4-win64.zip"),
        ("win64_before_other", [lr, other, win], win),
        ("other_x64_name", [lr, other], other),
    ]
    for label, names, expected in lists:
        names = names + ["SHA256SUMS.txt"]
        for order, listed in (("listed", names), ("reversed", names[::-1]),
                              ("sorted", sorted(names, key=str.lower))):
            yield "%s_%s" % (label, order), listed, expected


def prevent_sleep():
    try:
        k32 = ctypes.windll.kernel32
        k32.SetThreadExecutionState(0x80000000 | 0x00000001)
        return k32
    except Exception:
        return None


def allow_sleep(k32):
    if k32 is not None:
        try:
            k32.SetThreadExecutionState(0x80000000)
        except Exception:
            pass


class FakeServer:
    def __init__(self):
        self.routes = {}
        self.requests = []
        outer = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                pass

            def do_GET(self):
                outer.requests.append(self.path)
                body = outer.routes.get(self.path)
                if body is None:
                    self.send_response(404)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.base = "http://127.0.0.1:%d" % self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.thread.start()

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()

    def set_asset_list(self, tag, names):
        release = {"tag_name": tag, "assets": [
            {"name": n, "browser_download_url": self.base + "/assets/" + n, "size": 1}
            for n in names]}
        self.routes["/repos/emperorgr/RomsetBOR/releases/latest"] = json.dumps(release).encode("utf-8")

    def set_release(self, tag, notes, zip_bytes, sums_body=None, extra_assets=None):
        url = self.base + "/repos/emperorgr/RomsetBOR/releases/latest"
        self.routes["/assets/engines.zip"] = zip_bytes
        assets = [{
            "name": ASSET_NAME,
            "browser_download_url": self.base + "/assets/engines.zip",
            "size": len(zip_bytes),
        }]
        if sums_body is not None:
            self.routes["/assets/SHA256SUMS.txt"] = sums_body
            assets.append({
                "name": "SHA256SUMS.txt",
                "browser_download_url": self.base + "/assets/SHA256SUMS.txt",
                "size": len(sums_body),
            })
        for name, path, body in (extra_assets or []):
            self.routes[path] = body
            assets.append({
                "name": name,
                "browser_download_url": self.base + path,
                "size": len(body),
            })
        release = {
            "tag_name": tag,
            "name": "RomsetBOR %s" % tag,
            "body": notes,
            "published_at": "2026-12-18T00:00:00Z",
            "html_url": "https://example.invalid/release",
            "assets": assets,
        }
        self.routes["/repos/emperorgr/RomsetBOR/releases/latest"] = json.dumps(release).encode("utf-8")


def make_zip(files):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for name, data in files.items():
            z.writestr(name, data)
    return buf.getvalue()


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def run(exe, args, env=None, cwd=None, timeout=60):
    e = os.environ.copy()
    if env:
        e.update(env)
    return subprocess.run(
        [str(exe)] + [str(a) for a in args],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        cwd=cwd,
        env=e,
        timeout=timeout,
        creationflags=0x08000000,
    )


def text(data):
    return data.decode("utf-8", "replace")


def prepare_target(base, exe, helper):
    base.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, base / "romsetbor.exe")
    shutil.copy2(helper, base / "romsetbor-updater.exe")
    (base / "romsetbor_full.exe").write_bytes(b"old-full")
    (base / "gamecontrollerdb.txt").write_bytes(b"old-db")
    (base / "romsetbor.ini").write_bytes(b"engine=4153\ncheck_updates_at_startup=on\n")
    (base / "docs").mkdir()
    (base / "docs" / "ROMSETBOR_OPTIONS.md").write_bytes(b"old-docs")
    (base / "game.pak").write_bytes(b"pak-data")
    (base / "Saves").mkdir()
    (base / "Saves" / "save.dat").write_bytes(b"user-save")
    (base / "captures").mkdir()
    (base / "captures" / "cap.png").write_bytes(b"user-capture")
    (base / "OpenBOR").mkdir()
    (base / "OpenBOR" / "keep.txt").write_bytes(b"user-settings")
    return base


def backup_dirs(target):
    root = target / "backups" / "updates"
    if not root.is_dir():
        return []
    return sorted([p for p in root.iterdir() if p.is_dir()], key=lambda p: p.name)


def wait_until(pred, timeout=20.0, interval=0.1):
    end = time.time() + timeout
    while time.time() < end:
        if pred():
            return True
        time.sleep(interval)
    return pred()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=str(REPO / "romsetbor.exe"))
    ap.add_argument("--helper", default=str(REPO / "romsetbor-updater.exe"))
    ap.add_argument("--log-dir", default=str(REPO / "logs" / "selfupdate_test"))
    ap.add_argument("--work-dir", default="")
    args = ap.parse_args()

    exe = Path(args.exe).resolve()
    helper = Path(args.helper).resolve()
    log_dir = Path(args.log_dir)
    log_dir.mkdir(parents=True, exist_ok=True)
    work_root = Path(args.work_dir) if args.work_dir else (log_dir / "work")
    if work_root.exists():
        shutil.rmtree(work_root)
    work_root.mkdir(parents=True, exist_ok=True)

    k32 = prevent_sleep()
    results = []
    log_lines = []

    def record(name, ok, detail):
        item = {"test": name, "ok": bool(ok), "detail": detail}
        results.append(item)
        line = "[%s] %s: %s" % ("PASS" if ok else "FAIL", name, detail)
        print(line, flush=True)
        log_lines.append(line)

    server = FakeServer()
    try:
        exe_bytes = exe.read_bytes()
        notes = "Release notes line one.\nSecond line: fixes and tests."
        new_zip = make_zip({
            "romsetbor.exe": exe_bytes,
            "romsetbor_full.exe": b"new-full",
            "gamecontrollerdb.txt": b"new-db",
            "docs/ROMSETBOR_OPTIONS.md": b"new-docs",
            "shaders/new.glslp": b"new-shader",
        })
        zip_hash = sha256_bytes(new_zip)
        env_base = {"ROMSETBOR_UPDATE_API_BASE": server.base}

        # ---------------------------------------------------------- config save
        cfg_dir = work_root / "config"
        cfg_dir.mkdir()
        cfg = cfg_dir / "romsetbor.ini"
        cfg.write_bytes(b"# keep comment\nengine=4153\nskip_intro=on\n")
        r1 = run(exe, ["--config", cfg, "--save-check-at-startup", "on"], timeout=20)
        after_on = cfg.read_bytes()
        r2 = run(exe, ["--config", cfg, "--save-check-at-startup", "off"], timeout=20)
        after_off = cfg.read_bytes()
        ok = (r1.returncode == 0 and r2.returncode == 0 and
              after_on.startswith(b"# keep comment\nengine=4153\nskip_intro=on\n") and
              b"check_updates_at_startup=on" in after_on and
              after_off.startswith(b"# keep comment\nengine=4153\nskip_intro=on\n") and
              b"check_updates_at_startup=off" in after_off)
        record("config_option_preserved", ok,
               "on=%r off=%r" % (text(after_on), text(after_off)))

        # ---------------------------------------------------------- semver ordering
        # The installed build is 1.0 beta 9 (tag v1.0-beta9 / semver
        # 1.0.0-beta.9). It must compare equal to its own tag, treat older
        # 1.0 beta 6 (v1.0-beta6) as not newer, and accept a newer beta.
        semver_ok = True
        semver_details = []
        for tag, expected_latest, expect_update in (
            ("v1.0-beta9", "1.0-beta9", False),
            ("v1.0.0-beta.9", "1.0.0-beta.9", False),
            ("v1.0-beta6", "1.0-beta6", False),
            ("v1.0-beta10", "1.0-beta10", True),
        ):
            server.set_release(tag, notes, new_zip,
                               sums_body=("%s  %s\n" % (zip_hash, ASSET_NAME)).encode("utf-8"))
            chk_v = run(exe, ["--check-updates"], env=env_base)
            pv = None
            try:
                pv = json.loads(text(chk_v.stdout))
            except Exception:
                pass
            ok_v = (chk_v.returncode == 0 and pv is not None and
                    pv.get("installed") == "1.0 beta 9" and
                    pv.get("latest") == expected_latest and
                    pv.get("update_available") is expect_update)
            semver_ok = semver_ok and ok_v
            semver_details.append("%s->%r" % (tag, pv))
        record("semver_beta9_order", semver_ok, " ".join(semver_details))

        # Directly confirm the updater ranks beta 9 newer than beta 6: an
        # otherwise identical copy reporting installed 1.0 beta 6 must see
        # v1.0-beta9 as an available update.
        beta6_bytes = exe_bytes.replace(b"1.0 beta 9", b"1.0 beta 6")
        beta6_exe = work_root / "installed_beta6.exe"
        beta6_exe.write_bytes(beta6_bytes)
        server.set_release(
            "v1.0-beta9", notes, new_zip,
            sums_body=("%s  %s\n" % (zip_hash, ASSET_NAME)).encode("utf-8"),
        )
        chk_b6 = run(beta6_exe, ["--check-updates"], env=env_base)
        pb6 = None
        try:
            pb6 = json.loads(text(chk_b6.stdout))
        except Exception:
            pass
        ok_b6 = (chk_b6.returncode == 0 and pb6 is not None and
                 pb6.get("installed") == "1.0 beta 6" and
                 pb6.get("latest") == "1.0-beta9" and
                 pb6.get("update_available") is True)
        record("semver_beta9_newer_than_beta6", ok_b6,
               "installed=%r latest=%r update=%r" % (
                   pb6.get("installed") if pb6 else None,
                   pb6.get("latest") if pb6 else None,
                   pb6.get("update_available") if pb6 else None))

        # ---------------------------------------------------------- asset choice
        wrong = []
        total = 0
        for label, names, expected in asset_pick_cases():
            total += 1
            server.set_asset_list("v1.0-beta9", names)
            res = run(exe, ["--check-updates"], env=env_base)
            out = text(res.stdout) + text(res.stderr)
            try:
                picked = json.loads(text(res.stdout)).get("asset") or None
            except Exception:
                picked = None
            if expected is None:
                good = (res.returncode != 0 and picked is None and
                        "has no Windows x64 update file" in out)
            else:
                good = res.returncode == 0 and picked == expected
            if not good:
                wrong.append("%s: got %r, want %r" % (label, picked, expected))
        record("asset_choice", not wrong,
               "%d of %d lists wrong %s" % (len(wrong), total, "; ".join(wrong)))

        # The checksum is looked up under the chosen file's own name.
        win_name = BETA6_ASSETS[0]
        lr_name = "romsetbor-1.0-beta6-libretro-windows-x64.zip"
        sums = "%s  %s\n%s  %s\n" % ("0" * 64, lr_name, zip_hash, win_name)
        server.set_release("v1.1.0-beta", notes, new_zip, sums_body=sums.encode("utf-8"))
        release_path = "/repos/emperorgr/RomsetBOR/releases/latest"
        release = json.loads(server.routes[release_path])
        release["assets"][0]["name"] = win_name
        release["assets"].insert(0, {
            "name": lr_name,
            "browser_download_url": server.base + "/assets/libretro.zip",
            "size": 1,
        })
        server.routes[release_path] = json.dumps(release).encode("utf-8")
        t_win = prepare_target(work_root / "win64_name", exe, helper)
        win_inst = run(t_win / "romsetbor.exe", ["--install-update"], env=env_base, timeout=60)
        win_swapped = wait_until(
            lambda: (t_win / "romsetbor_full.exe").read_bytes() == b"new-full", timeout=25)
        record("win64_name_checksum_install",
               win_inst.returncode == 0 and win_swapped,
               "rc=%d swapped=%s stderr=%r" % (win_inst.returncode, win_swapped, text(win_inst.stderr)))

        # ---------------------------------------------------------- happy path
        server.set_release(
            "v1.1.0-beta", notes, new_zip,
            sums_body=("%s  %s\n" % (zip_hash, ASSET_NAME)).encode("utf-8"),
        )
        target = prepare_target(work_root / "happy", exe, helper)
        chk = run(target / "romsetbor.exe", ["--check-updates"], env=env_base)
        parsed = None
        try:
            parsed = json.loads(text(chk.stdout))
        except Exception:
            pass
        ok = (chk.returncode == 0 and parsed is not None and
              parsed.get("installed") == "1.0 beta 9" and
              parsed.get("latest") == "1.1.0-beta" and
              parsed.get("update_available") is True and
              parsed.get("asset") == ASSET_NAME and
              "Release notes line one." in parsed.get("notes", ""))
        record("happy_check_metadata", ok,
               "rc=%d parsed=%r stderr=%r" % (chk.returncode, parsed, text(chk.stderr)))

        inst = run(target / "romsetbor.exe", ["--install-update"], env=env_base, timeout=60)
        swapped = wait_until(
            lambda: (target / "romsetbor_full.exe").read_bytes() == b"new-full" and
                    (target / "gamecontrollerdb.txt").read_bytes() == b"new-db" and
                    (target / "docs" / "ROMSETBOR_OPTIONS.md").is_file() and
                    (target / "docs" / "ROMSETBOR_OPTIONS.md").read_bytes() == b"new-docs" and
                    (target / "shaders" / "new.glslp").read_bytes() == b"new-shader",
            timeout=25)
        bdirs = backup_dirs(target)
        protected_ok = (
            (target / "romsetbor.ini").read_bytes() == b"engine=4153\ncheck_updates_at_startup=on\n" and
            (target / "game.pak").read_bytes() == b"pak-data" and
            (target / "Saves" / "save.dat").read_bytes() == b"user-save" and
            (target / "captures" / "cap.png").read_bytes() == b"user-capture" and
            (target / "OpenBOR" / "keep.txt").read_bytes() == b"user-settings")
        backup_ok = False
        if bdirs:
            b = bdirs[-1]
            backup_ok = (
                (b / "romsetbor.exe").is_file() and
                (b / "romsetbor.exe").read_bytes() == exe_bytes and
                (b / "romsetbor_full.exe").read_bytes() == b"old-full" and
                (b / "gamecontrollerdb.txt").read_bytes() == b"old-db" and
                (b / "docs" / "ROMSETBOR_OPTIONS.md").read_bytes() == b"old-docs" and
                not (b / "romsetbor.ini").exists() and
                not (b / "Saves").exists() and
                not (b / "game.pak").exists())
        stage_clean = not any((target / "updates_tmp").glob("stage-*")) if (target / "updates_tmp").is_dir() else True
        record("happy_install_swap_backup",
               inst.returncode == 0 and swapped and protected_ok and backup_ok and stage_clean,
               "rc=%d swapped=%s protected=%s backup=%s backup_dirs=%d stage_clean=%s stdout=%r stderr=%r" % (
                   inst.returncode, swapped, protected_ok, backup_ok, len(bdirs), stage_clean,
                   text(inst.stdout), text(inst.stderr)))

        rb = run(target / "romsetbor.exe", ["--rollback-update"], timeout=30)
        rolled = wait_until(
            lambda: (target / "romsetbor_full.exe").read_bytes() == b"old-full" and
                    (target / "gamecontrollerdb.txt").read_bytes() == b"old-db" and
                    (target / "docs" / "ROMSETBOR_OPTIONS.md").read_bytes() == b"old-docs" and
                    not (target / "shaders" / "new.glslp").exists(),
            timeout=25)
        version_gone = not (target / "version.txt").exists()
        protected_after = (
            (target / "romsetbor.ini").read_bytes() == b"engine=4153\ncheck_updates_at_startup=on\n" and
            (target / "game.pak").read_bytes() == b"pak-data" and
            (target / "Saves" / "save.dat").read_bytes() == b"user-save" and
            (target / "captures" / "cap.png").read_bytes() == b"user-capture")
        record("rollback_restores_engine_files",
               rb.returncode == 0 and rolled and version_gone and protected_after,
               "rc=%d rolled=%s created_shader_removed=%s version_txt_gone=%s protected=%s stdout=%r stderr=%r" % (
                   rb.returncode, rolled, not (target / "shaders" / "new.glslp").exists(),
                   version_gone, protected_after, text(rb.stdout), text(rb.stderr)))

        # ---------------------------------------------------------- hash mismatch
        server.set_release(
            "v1.1.0-beta", notes, new_zip,
            sums_body=("%s  %s\n" % ("0" * 64, ASSET_NAME)).encode("utf-8"),
        )
        t_mis = prepare_target(work_root / "mismatch", exe, helper)
        mis = run(t_mis / "romsetbor.exe", ["--install-update"], env=env_base, timeout=60)
        unchanged = (
            (t_mis / "romsetbor_full.exe").read_bytes() == b"old-full" and
            (t_mis / "gamecontrollerdb.txt").read_bytes() == b"old-db" and
            not (t_mis / "backups").exists() and
            (t_mis / "romsetbor.exe").read_bytes() == exe_bytes)
        err_txt = text(mis.stderr)
        record("hash_mismatch_refused",
               mis.returncode != 0 and "SHA-256 mismatch" in err_txt and "refusing" in err_txt and unchanged,
               "rc=%d unchanged=%s stderr=%r" % (mis.returncode, unchanged, err_txt))

        # ---------------------------------------------------------- missing hash
        server.set_release("v1.1.0-beta", notes, new_zip, sums_body=None)
        t_miss = prepare_target(work_root / "missing_hash", exe, helper)
        miss = run(t_miss / "romsetbor.exe", ["--install-update"], env=env_base, timeout=60)
        unchanged = (
            (t_miss / "romsetbor_full.exe").read_bytes() == b"old-full" and
            (t_miss / "gamecontrollerdb.txt").read_bytes() == b"old-db" and
            not (t_miss / "backups").exists() and
            (t_miss / "romsetbor.exe").read_bytes() == exe_bytes)
        err_txt = text(miss.stderr)
        record("missing_hash_refused",
               miss.returncode != 0 and "no SHA-256 hash published" in err_txt and unchanged,
               "rc=%d unchanged=%s stderr=%r" % (miss.returncode, unchanged, err_txt))

        # ---------------------------------------------------------- Studio launch hidden
        cnt_before = len(server.requests)
        env_studio = {"ROMSETBOR_UPDATE_API_BASE": server.base, "ROMSET_STUDIO_LAUNCH": "1"}
        dump = run(exe, ["--update-menu-dump"], env=env_studio)
        dump2 = run(exe, ["--update-menu-dump", "--studio-launch"], env=env_base)
        chk_studio = run(exe, ["--check-updates"], env=env_studio)
        inst_studio = run(exe, ["--install-update"], env=env_studio)
        no_requests = len(server.requests) == cnt_before
        studio_ok = (
            dump.returncode == 0 and text(dump.stdout).strip() == "UPDATES_DISABLED" and
            dump2.returncode == 0 and text(dump2.stdout).strip() == "UPDATES_DISABLED" and
            "Check for updates" not in text(dump.stdout) and
            chk_studio.returncode != 0 and "disabled" in text(chk_studio.stderr).lower() and
            inst_studio.returncode != 0 and "disabled" in text(inst_studio.stderr).lower() and
            no_requests)
        normal_dump = run(exe, ["--update-menu-dump"], env=env_base)
        normal_ok = ("Check for updates" in text(normal_dump.stdout) and
                     "Check at startup:" in text(normal_dump.stdout) and
                     "Rollback last update" in text(normal_dump.stdout))
        record("studio_launch_hidden_disabled", studio_ok and normal_ok,
               "normal_dump=%r studio_dump=%r switch_dump=%r check_rc=%d install_rc=%d http_requests=%d normal=%s" % (
                   text(normal_dump.stdout).strip(), text(dump.stdout).strip(),
                   text(dump2.stdout).strip(), chk_studio.returncode,
                   inst_studio.returncode, len(server.requests) - cnt_before, normal_ok))

        # ---------------------------------------------------------- helper waits for PID
        wait_target = work_root / "pid_wait"
        wait_target.mkdir()
        (wait_target / "romsetbor_full.exe").write_bytes(b"old-wait")
        stage = work_root / "pid_wait_stage"
        stage.mkdir()
        (stage / "romsetbor_full.exe").write_bytes(b"new-wait")
        (stage / "update_manifest.txt").write_text("romsetbor_full.exe\n", encoding="utf-8")
        child = subprocess.Popen(
            [sys.executable, "-c", "import time; time.sleep(1.8)"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            creationflags=0x08000000)
        log = wait_target / "backups" / "updates" / "updater.log"
        up = subprocess.Popen(
            [str(helper), "--wait-pid", str(child.pid), "--stage", str(stage),
             "--target", str(wait_target), "--backup-root", str(wait_target / "backups" / "updates"),
             "--log", str(log), "--version", "1.1.0-beta"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            creationflags=0x08000000)
        time.sleep(0.8)
        untouched_while_alive = (wait_target / "romsetbor_full.exe").read_bytes() == b"old-wait"
        child.wait(timeout=10)
        up.wait(timeout=15)
        swapped_after_exit = (wait_target / "romsetbor_full.exe").read_bytes() == b"new-wait"
        record("helper_waits_for_pid",
               untouched_while_alive and swapped_after_exit and up.returncode == 0,
               "untouched_while_alive=%s swapped_after_exit=%s helper_rc=%d" % (
                   untouched_while_alive, swapped_after_exit, up.returncode))

    finally:
        server.close()
        allow_sleep(k32)

    all_ok = all(r["ok"] for r in results)
    summary = {"all_ok": all_ok, "exe": str(exe), "helper": str(helper), "tests": results}
    (log_dir / "self_update_test_results.json").write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    (log_dir / "self_update_test_output.log").write_text(
        "\n".join(log_lines) + "\n", encoding="utf-8")
    print("ALL_OK", all_ok)
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
