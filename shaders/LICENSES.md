# Bundled shader sources and licenses

These files are curated copies from
[libretro/glsl-shaders](https://github.com/libretro/glsl-shaders). Each file
keeps its original copyright/license header. This file records the upstream
paths and the license family; the per-file header is authoritative.

| Local file / directory | Upstream source | License |
|---|---|---|
| `shaders/sharp-bilinear-simple.glsl` | `interpolation/shaders/sharp-bilinear-simple.glsl` | Public domain (rsn8887 / TheMaister) |
| `shaders/xbr-lv2.glsl` | `xbr/shaders/xbr-lv2.glsl` | MIT-style (Hyllian) |
| `shaders/super-xbr/` | `xbr/shaders/super-xbr/` | MIT-style (Hyllian) |
| `shaders/scalefx-pass*.glsl` | `scalefx/shaders/` | MIT-style (Sp00kyFox) |
| `shader-files/hqx-pass*.glsl` | `hqx/shader-files/` | LGPL (Maxim Stepin, Cameron Zemek, Jules Blok) |
| `resources/hq2x.png`, `resources/hq3x.png` | `hqx/resources/` | Same hqx project terms; see hqx upstream |
| `shaders/crt-easymode.glsl` | `crt/shaders/crt-easymode.glsl` | GPL (EasyMode) |
| `shaders/crt-lottes.glsl` | `crt/shaders/crt-lottes.glsl` | Public domain (Timothy Lottes) |
| `shaders/crt-geom.glsl` | `crt/shaders/crt-geom.glsl` | GPL v2+ (cgwg, Themaister, DOLLS) |
| `shaders/guest/` | `crt/shaders/guest/` | GPL v2+ (guest(r)) |

`shaders/scanlines-simple.glsl` is an original FartsBOR shader, released as
public domain.

Preset files (`.glslp`) are minimal libretro-format presets for these sources;
they are derived from the corresponding upstream presets where applicable.
