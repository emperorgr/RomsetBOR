# RomsetBOR 1.0 beta 8 - release notes

**Release label:** RomsetBOR 1.0 beta 8  
**Tag / semver:** `v1.0-beta8` / `1.0.0-beta.8`  
**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 8 is a public beta of the multi-engine OpenBOR host fork of
FartsBOR/OpenBOR, made for Romset Studio but usable standalone. It is mainly
about Final Fight LNS games.

## Save states from earlier versions do not load

**Save states made with beta 7 or older will not load in beta 8.** A state
loads only in the build and engine that made it. Before updating, finish or
save inside the game if you want to keep your place. In-game saves and high
scores are separate files; this release does not move or convert them.

## Downloads

| Asset | Platform | Status / contents |
|---|---|---|
| `RomsetBOR-1.0-beta8-win64.zip` | Windows x64 | **Supported** standalone: `romsetbor.exe` (9 main engines), `romsetbor_full.exe` (44 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-windows-x86_64.zip` | Windows x64 | The same file as the win64 zip, under the name the updater looks for first |
| `romsetbor-1.0-beta8-libretro-windows-x64.zip` | RetroArch Windows x64 | **BETA, untested** in this release |
| `romsetbor-1.0-beta8-linux-x64.tar.gz` | Linux x64 | **BETA**: standalone (9 main engines), docs, shaders |
| `romsetbor-1.0-beta8-linux-arm64.tar.gz` | Linux ARM64 | **BETA, untested** |
| `romsetbor-1.0-beta8-macos-x64.zip` | macOS Intel | **BETA, untested**, unsigned, best-effort |
| `romsetbor-1.0-beta8-libretro-*.zip` | RetroArch Linux, macOS Intel, Android arm64 | **BETA**, untested with LNS games |

The Linux, macOS and Android packages are built by GitHub Actions and appear on
the release when that build finishes. Download `SHA256SUMS.txt` from the release
and check the files you download. Apple Silicon Macs are not in this release.

## What's new

* **New engine `6330-LNS`** in both programs. It is built from the Final Fight
  LNS team's OpenBOR fork by Gonzalo Martín Villaescusa,
  <https://github.com/gonzalomvp/openbor> (branch `v6330-fflns`, BSD 3-clause;
  Copyright (c) 2003 Roel van Mastbergen & Senile Team, 2004 OpenBOR Team; see
  `LICENSES.txt`).
* **Engine `6330`** is now also in the standard `romsetbor.exe`.
* **Automatic choice**: games that use the LNS `selectcol` command and are not
  marked as another build, and four known Final Fight LNS Ultimate editions,
  start on `6330-LNS`. `--engine` still overrides.
* **Less work with big LNS games**: characters on the select screen are loaded
  partially and completed when they enter play (the LNS team's method), and
  internal lists are allocated at their exact size. No speed figures were
  measured.
* **4 GiB memory limit** in the 64-bit standalone programs (was 1.5 GiB;
  libretro cores keep 1.5 GiB).
* **Final Fight LNS Ultimate** Orochi Tribes, V 0.4 Capcom All Stars SE, Napalm
  Hack V1.1b and V04.3 now load and reach a fight on Windows.

## What was tested, and what was not

* Windows x64 standalone: the four editions above loaded, reached a fight and
  reproduced the same picture after saving and loading a state. Orochi Tribes
  was also played by hand, on an earlier build of this code. Five other games on engines 4153, 6391, 7735 and
  8025 showed the same pictures as beta 7.
* The automated test player reported "returned to the menu right after the
  fight started" on all four editions. The older `6330` engine gave the same
  report for the two editions compared. The cause is not known.
* Not tested: playing LNS games to the end, two players, the Windows libretro
  cores, LNS games on Linux, macOS or Android.
* **Final Fight LNS v2.9.2 Arranged does not load.** It is not a 6330 game.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). Full credits are in
[CREDITS.md](CREDITS.md), licences in [LICENSE](LICENSE) and
[LICENSES.txt](LICENSES.txt), and the dated history in
[CHANGES.md](CHANGES.md).
