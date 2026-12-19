# Additional platforms and libretro cores (BETA, untested)

**Everything on this page is BETA and untested by the release maintainer**
unless a section explicitly says otherwise. **Windows x64 remains the primary
tested release.** The Linux x64 and macOS builds are CI-built; Linux ARM64,
macOS x64, Raspberry Pi, Linux handhelds, RetroArch and Android packages are
build-verified only (and Android/ARM64 are best-effort). Please report issues
through GitHub Issues with your OS/device, CPU architecture and RetroArch
version: <https://github.com/emperorgr/RomsetBOR/issues>.

## Available artifacts

| Artifact | Contents | Status |
|---|---|---|
| `romsetbor-1.0-beta3-linux-x64.tar.gz` | Standalone `romsetbor` (7 main engines), docs, shaders | BETA |
| `romsetbor-1.0-beta3-linux-arm64.tar.gz` | Standalone `romsetbor` (7 main engines), docs, shaders, ARM64 | BETA, untested |
| `romsetbor-1.0-beta3-macos-arm64.zip` | Standalone `romsetbor` (7 main engines), unsigned | BETA, untested |
| `romsetbor-1.0-beta3-macos-x64.zip` | Standalone `romsetbor` (7 main engines), unsigned, best-effort | BETA, untested |
| `romsetbor-1.0-beta3-libretro-linux-x64.zip` | `romsetbor_libretro.so` + `romsetbor_libretro.info` | BETA |
| `romsetbor-1.0-beta3-libretro-linux-arm64.zip` | `romsetbor_libretro.so` + `romsetbor_libretro.info` | BETA, untested |
| `romsetbor-1.0-beta3-libretro-macos-arm64.zip` | `romsetbor_libretro.dylib` + `romsetbor_libretro.info` | BETA, untested |
| `romsetbor-1.0-beta3-libretro-macos-x64.zip` | `romsetbor_libretro.dylib` + `romsetbor_libretro.info` | BETA, untested |
| `romsetbor-1.0-beta3-libretro-android-arm64.zip` | `romsetbor_libretro_android.so` + `romsetbor_libretro.info` (Android 8.0+) | BETA, untested, best-effort |
| `romsetbor-1.0-beta3-libretro-windows-x64.zip` | `romsetbor_libretro.dll` + `romsetbor_full_libretro.dll` and their `.info` files; built locally, attached by hand at release time | BETA |
| `RomsetBOR-1.0-beta3-win64.zip` | Windows standalone (7 + 43 engines), libretro DLLs, updater, shaders, docs | primary tested release |

The Windows standalone zip also contains the same libretro DLLs; the separate
`libretro-windows-x64.zip` is a convenience for RetroArch users who only want
the cores. The 43-build `romsetbor_full` libretro core is built for Windows only
at present; Linux/macOS/Android libretro packages contain the 7 main engines
(3711, 4153, 6391, 7555, 7735, 8025, 8025_webm).

## Raspberry Pi (Linux ARM64) — BETA, untested

Requires a **64-bit** OS (Raspberry Pi OS 64-bit, Ubuntu 24.04 arm64 or
similar); 32-bit Raspberry Pi OS and ARMv7 are not built.

1. Install runtime dependencies (Debian/Ubuntu package names):
   ```sh
   sudo apt-get update
   sudo apt-get install libsdl2-2.0-0 libgl1 libgl1-mesa-dri
   ```
2. Extract the tarball and run:
   ```sh
   tar -xzf romsetbor-1.0-beta3-linux-arm64.tar.gz
   cd romsetbor-1.0-beta3-linux-arm64
   chmod +x romsetbor
   ./romsetbor --version
   ./romsetbor --save-dir ~/.romsetbor "/path/to/My Game.pak"
   ```
3. The standalone build needs a working OpenGL/Mesa desktop driver. On a
   headless or minimal image use `--video-driver sdl` to fall back to SDL
   software scaling. On Raspberry Pi 4/5 with a desktop session, GLES/GL
   drivers from the distribution package are used.
4. Alternative on RetroArch/Lakka: use the ARM64 libretro package
   `romsetbor-1.0-beta3-libretro-linux-arm64.zip` (see RetroArch notes below).
   The standalone `romsetbor` does not run on Lakka's read-only root.

## Linux handhelds (ARM64) — BETA, untested

This covers 64-bit ARM Linux handhelds/handheld distributions that can run
glibc binaries from a terminal (for example ArkOS/JELOS-style images on
RG353/RG552/RK3566-class devices, or a 64-bit Ubuntu/Debian chroot). Firmware
with a 32-bit userland, musl-only images or read-only roots cannot run this
tarball.

1. Copy `romsetbor-1.0-beta3-linux-arm64.tar.gz` to the device, extract it to
   the SD card or home directory, `chmod +x romsetbor`.
2. Install `libsdl2-2.0-0`, `libgl1` and `libgl1-mesa-dri` with the image's
   package manager if they are not already present.
3. Launch from a terminal with an explicit save directory on writable storage:
   ```sh
   ./romsetbor --save-dir /roms/romsetbor "/roms/ports/My Game.pak"
   ```
   `standalone/gamecontrollerdb.txt` is included; map pads with
   `--controls` / the F1 menu if the image's controller database differs.
4. If your firmware runs RetroArch, prefer the libretro core
   (`romsetbor-1.0-beta3-libretro-linux-arm64.zip`); the standalone binary is
   not integrated into EmulationStation menus.

The standalone binary is not built for 32-bit ARM, and self-update remains
Windows-only.

## RetroArch / libretro cores — BETA, untested

The core is `romsetbor_libretro` with the 7 main engines. Content can be a
`.pak`, an unpacked game folder (`data/models.txt`) or a single-game `.zip`
(`supported_extensions = "pak|zip"`). Load content by full path
(`needs_fullpath = "true"`). Settings, saves and logs go under
`<save directory>/OpenBOR/<engine>/`. Frontend save states and cheats are not
implemented in the libretro core (`savestate = "false"`, `cheats = "false"`).

Manual installation (RetroArch's online core downloader does not carry
RomsetBOR):

* **Linux x64 / Linux ARM64**: unzip the matching
  `romsetbor-1.0-beta3-libretro-<platform>.zip` and copy
  `romsetbor_libretro.so` and `romsetbor_libretro.info` into RetroArch's
  `cores/` directory (or `~/.config/retroarch/cores/`). On ARM pick
  `linux-arm64`, not `linux-x64`.
* **macOS arm64 / x64**: unzip the matching package, copy
  `romsetbor_libretro.dylib` and `romsetbor_libretro.info` into RetroArch's
  `cores/` directory. The core is unsigned; clear the quarantine flag if
  macOS blocks it:
  ```sh
  xattr -dr com.apple.quarantine romsetbor_libretro.dylib
  ```
* **Windows x64**: copy `romsetbor_libretro.dll` and
  `romsetbor_libretro.info` (and optionally the 43-engine
  `romsetbor_full_libretro.dll` / `romsetbor_full_libretro.info`) into
  RetroArch's `cores/` directory. The DLLs are self-contained (no
  `libwinpthread-1.dll`).
* **Android arm64**: see the Android section below.

In RetroArch, select **Load Core → RomsetBOR**, then load the content. Choose
the engine with the **Engine version** core option (`auto` by default) or a
`[ob<build>]` file-name tag (e.g. `My Game [ob6391].pak`).

### Attaching the locally built Windows libretro zip at release time

The Windows libretro package is **not built by GitHub CI** because the Windows
standalone release zip already contains the DLLs. Build it locally on Windows
(MSYS2 UCRT64) from the release tag/commit:

```sh
./tools/build-libretro-windows-release.sh
# -> dist/romsetbor-1.0-beta3-libretro-windows-x64.zip
```

Then attach it to the existing release and merge its checksum into the release
`SHA256SUMS.txt` (the same way the workflow merges CI artifacts):

```sh
./tools/attach-release-asset.sh v1.0-beta3 \
    dist/romsetbor-1.0-beta3-libretro-windows-x64.zip
```

Do not create a new release for this asset; the existing release tag is reused.

## Android (ARM64, RetroArch) — BETA, untested, best-effort

RetroArch Android expects the core file name `romsetbor_libretro_android.so`.
The CI `android-arm64` job cross-compiles the 7-engine core with Android NDK
r28c for `arm64-v8a` / API 26 (Android 8.0+) and packages it with
`romsetbor_libretro.info` as
`romsetbor-1.0-beta3-libretro-android-arm64.zip`. The library is linked with
16 KiB page alignment (`-Wl,-z,max-page-size=16384`) for Android 15+ arm64
devices.

Install notes (untested):

1. Unzip `romsetbor-1.0-beta3-libretro-android-arm64.zip`.
2. Copy `romsetbor_libretro_android.so` to RetroArch's cores directory
   (`RetroArch/cores/` on shared storage or the app's private data directory,
   depending on your RetroArch install) and `romsetbor_libretro.info` to the
   matching `info/` or `cores/` location used by your build. Keep the
   `_android` suffix in the `.so` file name; RetroArch Android looks for it.
3. In RetroArch Android select **Load Core → RomsetBOR** and load a `.pak`,
   unpacked game folder or single-game `.zip` from storage you have granted
   RetroArch access to.
4. If RetroArch does not list the core, it may require the `.info` file next to
   the core under the exact name `romsetbor_libretro.info`; check RetroArch's
   log for the detected core path.

Known limitations / what is missing for Android:

* There is no standalone Android app or APK; only the libretro core is built,
  intended for RetroArch Android.
* Only `arm64-v8a` is built (no `armeabi-v7a`/`x86_64`), and the build targets
  API 26 (Android 8.0+) because libvpx's WebM thread naming needs
  `pthread_setname_np` (added in API 26). Older Android versions are not
  supported by this core build.
* The core uses the libretro software framebuffer path and has **not been run
  on a device** by the maintainer; touch controls, storage permissions,
  suspend/resume and audio latency are untested.
* If the `android-arm64` CI job fails, its workflow log shows the exact NDK
  error; the job is marked best-effort and does not block the release. In that
  case attach the Windows libretro zip by hand as described above and build
  the Android core locally with the same command as the workflow (`make
  platform=android CC=<ndk>/aarch64-linux-android26-clang OBJCOPY=<ndk>/llvm-objcopy
  OBJDUMP=<ndk>/llvm-objdump ENGINES="3711 4153 6391 7555 7735 8025 8025_webm"`).

## Building these platforms locally

```sh
# Linux x64 / ARM64 standalone (7 main engines)
make -j"$(nproc)" platform=unix \
  ENGINES="3711 4153 6391 7555 7735 8025 8025_webm" standalone

# Linux x64 / ARM64 or macOS libretro core
make -j"$(nproc)" platform=unix ENGINES="3711 4153 6391 7555 7735 8025 8025_webm"
make -j"$(sysctl -n hw.ncpu)" platform=osx ENGINES="3711 4153 6391 7555 7735 8025 8025_webm"

# Android arm64-v8a libretro core (NDK r28c, API 26)
TC="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
make -j"$(nproc)" platform=android \
  CC="$TC/aarch64-linux-android26-clang" \
  OBJCOPY="$TC/llvm-objcopy" OBJDUMP="$TC/llvm-objdump" AR="$TC/llvm-ar" \
  ENGINES="3711 4153 6391 7555 7735 8025 8025_webm"
```

CI test builds (no release upload):

```sh
gh workflow run release.yml --repo emperorgr/RomsetBOR \
  -f mode=test-build
gh run list --repo emperorgr/RomsetBOR --workflow release.yml
```

Normal releases still run the same workflow with `mode=release` (or on a
published release) and merge all produced artifacts into the release
`SHA256SUMS.txt`.
