# RomsetBOR 1.0 beta 9 - release notes

**Release label:** RomsetBOR 1.0 beta 9  
**Tag / semver:** `v1.0-beta9` / `1.0.0-beta.9`  
**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 9 is a public beta of the multi-engine OpenBOR host fork of
FartsBOR/OpenBOR, made for Romset Studio but usable standalone. It covers Final
Fight LNS games, a reworked F1 menu, new cheats and many fixes.

## Save states from earlier versions do not load

**Save states made with beta 8 or older will not load in beta 9.** A state
loads only in the build and engine that made it. Before updating, finish or
save inside the game if you want to keep your place. In-game saves and high
scores are separate files and are not affected by this.

## Downloads

| Asset | Platform | Status / contents |
|---|---|---|
| `RomsetBOR-1.0-beta9-win64.zip` | Windows x64 | **Supported** standalone: `romsetbor.exe` (9 main engines), `romsetbor_full.exe` (44 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-windows-x86_64.zip` | Windows x64 | The same file as the win64 zip, under the name the updater looks for first |
| `romsetbor-1.0-beta9-libretro-windows-x64.zip` | RetroArch Windows x64 | **BETA**, not tried in RetroArch |
| `romsetbor-1.0-beta9-linux-x64.tar.gz` | Linux x64 | **BETA, untested**: standalone (9 main engines), docs, shaders |
| `romsetbor-1.0-beta9-linux-arm64.tar.gz` | Linux ARM64 | **BETA, untested** |
| `romsetbor-1.0-beta9-macos-x64.zip` | macOS Intel | **BETA, untested**, unsigned, best-effort |
| `romsetbor-1.0-beta9-libretro-*.zip` | RetroArch Linux, macOS Intel, Android arm64 | **BETA, untested** |

The Linux, macOS and Android packages are built by GitHub Actions and appear on
the release when that build finishes. Download `SHA256SUMS.txt` from the release
and check the files you download. Apple Silicon Macs are not in this release.

## What's new

* The F1 menu has tabs (Game, Cheats, Moves, Controls, System), selectable
  colour themes and shader controls (standalone; shaders need the OpenGL video
  path).
* New cheats: unlimited ammo, infinite special gauge and **Give weapon**.
* A game database (`romsetbor_gamedb.txt` beside the program or core) helps
  pick the engine for known games.
* Many fixes from a code audit: saves and backups, save states, self-update,
  menu, video, shaders, detection, cheats, macros and loose-file game info.
* Windows libretro cores now open games and save in folders with non-English
  names.
* `--saves-with-game` (standalone, off by default) keeps a loose game's saves
  next to its `.pak`.
* **Final Fight LNS v2.9.2 Arranged loads.** Its pak comes in two parts,
  `<name>.pak` and `<name>.pak.001`. Keep both in the same folder under
  matching names.
* **`--unlock-secrets` for LNS games** writes what the game's own unlocks ask
  for into its `.sav` file. A missing file is created; an existing one is copied
  to `.sav.bak` (`.bak2`, ...) first and its clear count is only ever raised.
  The libretro cores do not have this option.
* The same save is written for other games that lock playable characters by
  clear count (main engines only, not the extra ones in `romsetbor_full.exe`).
* **`--extract-info`** reads split LNS paks. An info file written by hand (empty
  `pak_sha256`) is left as it is.

## What was tested, and what was not

* Windows x64 standalone, `romsetbor.exe` and `romsetbor_full.exe`: v2.9.2
  Arranged and the Ultimate editions Orochi Tribes, V 0.4 Capcom All Stars SE,
  Napalm Hack V1.1b and V04.3 loaded and the test player reached a fight. The
  unlock save was created, and an existing one was backed up before it was
  raised (temporary save folders).
* v2.9.2 Arranged with all players unlocked was also played by hand, on an
  earlier build of this code.
* Five other games showed the same pictures as beta 8 and saved and loaded a
  state.
* Save states made with beta 8 were checked and are refused by beta 9.
* The updater tests passed, and beta 8 saw a mock beta 9 release as an update.
* After the audit fixes: Windows, and the Linux standalone and core, compile;
  the Windows libretro cores ran a sample game from a Greek and Japanese folder
  name under Wine.
* Not tested: playing LNS games to the end, two players, RetroArch with these
  cores, Linux beyond a short run, macOS, Android.

The later additions (menu, themes, cheats, database, audit fixes) were built
for Windows and tried only in part; treat them as beta.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). The `6330-LNS` engine comes
from the Final Fight LNS team's OpenBOR fork by Gonzalo Martín Villaescusa.
Full credits are in [CREDITS.md](CREDITS.md), licences in [LICENSE](LICENSE) and
[LICENSES.txt](LICENSES.txt), and the dated history in [CHANGES.md](CHANGES.md).
