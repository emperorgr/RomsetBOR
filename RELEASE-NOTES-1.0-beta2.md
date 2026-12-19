# RomsetBOR 1.0 beta 2 — release notes

**Release label:** RomsetBOR 1.0 beta 2  
**Tag / semver:** `v1.0-beta2` / `1.0.0-beta.2`  
(The Romset Studio application keeps its own 1.0.0 version; each bundled
OpenBOR engine keeps its upstream build number.)

**Repository:** <https://github.com/emperorgr/RomsetBOR>

RomsetBOR 1.0 beta 2 is the second public beta of the multi-engine OpenBOR
host fork of FartsBOR/OpenBOR, made for Romset Studio but usable standalone.
This release focuses on compatibility tolerance, crash fixes, and safer
automation.

## Downloads

| Asset | Platform | Contents |
|---|---|---|
| `RomsetBOR-1.0-beta2-win64.zip` | Windows x64 (supported) | `romsetbor.exe` (7 main engines), `romsetbor_full.exe` (43 engines), both libretro cores + `.info`, `romsetbor-updater.exe`, shaders, controller database and docs |
| `romsetbor-1.0-beta2-linux-x64.tar.gz` | Linux x64 (**BETA**) | `romsetbor` standalone with the 7 main engines plus docs/shaders |
| `romsetbor-1.0-beta2-macos-arm64.zip` | macOS Apple Silicon (**BETA**, untested) | `romsetbor` standalone with the 7 main engines plus docs/shaders |
| `romsetbor-1.0-beta2-macos-x64.zip` | macOS Intel (**BETA**, untested, when built) | `romsetbor` standalone with the 7 main engines plus docs/shaders |

Download `SHA256SUMS.txt` from the release and verify every downloaded asset.
Linux and macOS packages are built by GitHub Actions on release publication;
the Windows package is the primary tested build.

## What's new in 1.0 beta 2

### Dungeon Magic heap corruption fixed (root cause: model defense/offense overflow)

Dungeon Magic (engine 4153) crashed with `0xC0000374` (heap corruption) after
lives/health/one-hit cheat runs. The root cause was not the cheat code: the
game defines `defense normal12`, `normal14`, `normal19` (`offense` too) without
setting `maxattacktypes`, so the model loader wrote `newchar->defense` and
`newchar->offense_factors` past the allocated arrays (`normalN + STA_ATKS - 1`
beyond `max_attack_types`). That corrupted the heap; the cheat runs merely
changed heap layout enough to expose it during shutdown/loading.

* Bounds-checked dynamic `normalN` defense/offense parsing in **all 43 engine
  sources** (main 7 + extras 36), warning and ignoring out-of-range entries
  instead of writing out of bounds.
* Retested Dungeon Magic on 4153: baseline, lives, credits, health, one-hit and
  combined cheat runs all exit cleanly with `Gameplay OK`.

### Game-content tolerance (warn to log + continue)

Missing or malformed game content no longer aborts the engine; default
behaviour for games that load cleanly is unchanged:

* **Duplicate model names**: keep the first definition, warn, and return the
  existing model instead of exiting (`Digging2` in Godzilla Ultraman Gamera 3.0,
  `B-RikiEF-A` in Nekketsu Kouha Kunio-Kun Re v0.03).
* **Missing alternate palette files**: skip the palette, free the tentative
  allocation, warn, and keep loading (`rflames.txt` in Mortal Kombat - The
  Chosen One v0.6.3).
* **Missing sprite frame images**: skip the missing frame as an invisible frame
  with a warning instead of aborting (`breath01.png` referenced by `rflames.txt`).
* **Malformed `cancel` with missing hit count**: default the hit count to `0`
  (no hit requirement) and warn without losing the following input token
  (`cancel 3 5 a freespecial6` in Mothra 2019 for Godzilla Ultraman Gamera 3.0).

Retest results for the previously failing new games:

* **Godzilla Ultraman Gamera 3.0**: loads and reaches `Gameplay OK` on engines
  7555, 7735 and 8025 (8025 previously rejected the malformed cancel; 7555/7735
  aborted on the duplicate model).
* **Mortal Kombat - The Chosen One v0.6.3**: loads and reaches gameplay on
  engine 8025 after palette + missing-frame tolerance; 7555/7735/4153/3711 still
  have unrelated script/content issues (documented below).
* **Nekketsu Kouha Kunio-Kun Re v0.03**: loads and reaches `Gameplay OK` on
  engines 7735, 7555, 6391 and 8025 after duplicate-model tolerance.
* **KunioLA v1.52**: all cheats (lives, credits, health, one-hit, unlock) pass
  on 8025; random start-as and `--start-as random` pass across seeds 1-5,
  choosing different selectable players.
* **Final Blow Beta v1.0**: still not supported; its `data/scripts/scripts.openbor`
  declares a duplicate parameter (`spawnbind2`) and calls it with missing
  arguments. This is a game script bug; no safe generic tolerance was added.

### `--start-as random`

`--start-as random` is now a special token: it picks a truly random selectable
player model from the playable cache instead of a fixed model. The selection is
seeded per run (PID + address mix, logged), reproducible with
`ROMBOR_START_AS_SEED=<n>`, excludes the placeholder model literally named
`random`, and logs the seed and chosen character in the engine log and
`ROMBOR_CHEAT_JSON`. Retested KunioLA v1.52 across multiple seeds (different
selectable players chosen each seed) plus other start-as games.

### Custom-engine / broken-download titles documented

* **Not supported (custom engine)** — the 5 folders without a standard `.pak`
  (Downtown Nekketsu Monogatari Demo, FINAL DOUBLE DRAGON v2.2, New Double
  Dragon IV, Ninja Warriors Again RX, Power Rangers It's Morphin' Time) are
  OpenBOR-based games packaged in **Enigma Virtual Box (EVB)** containers or
  embedded in the executable (`.enigma1`/`.enigma2`, `EVB\0@\0\0\0`). They are
  not loose OpenBOR data folders and not standard PACK/SPAK paks, so RomsetBOR
  cannot run them read-only; listed as **not supported (custom engine)**.
* **Broken downloads** — the 6 zero-byte placeholder `.pak` files from the
  incoming batch (Avengers Template 2, Demon Sluga 2021-10-09, FightForever —
  Demo 4.7 final, Mass Effect - Dark Corners of the Galaxy 0.5, Openbor
  Sailormoon 2022.06.24, Shinobi III v0.5) are documented as **broken
  downloads** (0-byte files can never be loaded as a pak). On the current S:
  library five of these titles have non-zero replacement PACK files; FightForever
  remains an EVB custom container (not supported).

### Build, tests, updater and release hygiene

* Rebuilt all 7 main + 36 extra engines (43 builds), both standalone
  executables, both libretro DLLs and `romsetbor-updater.exe` with zero source
  warnings.
* Gameplay regression sample across all main engines (including LNS, KoV,
  Golden Axe Myth, AvP and TMNT): **32/32 pass**. Changed-game gameplay and
  cheat retests pass (Dungeon Magic baseline and all cheats exit 0; Godzilla,
  Mortal Kombat, Nekketsu and KunioLA retests pass; 13/13 seeded start-as runs
  pass). Self-update integration tests pass, with `v1.0-beta2` parsed equal to
  installed `1.0 beta 2` and newer than `1.0 beta`.
* Version label updated to **1.0 beta 2** in the binaries, libretro metadata
  and docs. The self-updater parses `1.0 beta 2`, `v1.0-beta2` and
  `1.0.0-beta.2` equivalently and sees `v1.0-beta2` as newer than the previous
  `1.0 beta` label.
* Compatibility cache backed up and updated for the retested games (32 user
  marks preserved); bundled test-results database regenerated in both data
  folders (502 records, version 2026-12-19) and `docs/TESTED-GAMES.md`
  regenerated (502 games, 499 gameplay passes, 292 pass all tests).

## Install and run

* **Windows x64**: unzip `RomsetBOR-1.0-beta2-win64.zip` and run
  `romsetbor.exe "Game.pak"` (or `romsetbor_full.exe` for all 43 builds). Keep
  the executables, DLLs/INFO files, `romsetbor-updater.exe`, shaders and
  `gamecontrollerdb.txt` together.
* **Linux x64 (BETA)**: install runtime SDL2 and OpenGL
  (`sudo apt-get install libsdl2-2.0-0 libgl1 libgl1-mesa-dri` on
  Debian/Ubuntu), extract the tarball, `chmod +x romsetbor` and run
  `./romsetbor "Game.pak"`.
* **macOS (BETA, untested, unsigned)**: `brew install sdl2`, unzip the archive
  for your CPU, then clear quarantine with
  `xattr -dr com.apple.quarantine ./romsetbor` or right-click → **Open**.
  Run `./romsetbor "Game.pak"`.

More detail, the full flag table and build instructions are in
[README.md](README.md), [docs/ROMSETBOR_OPTIONS.md](docs/ROMSETBOR_OPTIONS.md)
and [CHANGES.md](CHANGES.md). Tested games are listed in
[docs/TESTED-GAMES.md](docs/TESTED-GAMES.md).

## Feedback

Report issues at <https://github.com/emperorgr/RomsetBOR/issues>. Include the
version (**RomsetBOR 1.0 beta 2**), platform, engine build if known, game name
and steps to reproduce. Do not upload copyrighted game paks.

## Credits and licence

RomsetBOR is built on **OpenBOR** (OpenBOR Team / Senile Team, maintained by
DCurrent and contributors) and **FartsBOR** (zanac). The OpenBOR BSD 3-clause
licence and original notices are kept in [LICENSE](LICENSE); full attribution
and third-party library licences are in [CREDITS.md](CREDITS.md). The complete
dated history is in [CHANGES.md](CHANGES.md).
