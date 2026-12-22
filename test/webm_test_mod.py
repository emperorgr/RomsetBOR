#!/usr/bin/env python3
"""Synthetic games with WebM videos for engine 8025_webm.

Every video frame carries its own number as black and white blocks, and the
sound is a tone that changes every second (400 + 150 * second Hz), so a test can
read from the picture and the sound where a video is. Needs Pillow and ffmpeg.
"""
import math
import os
import struct
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_extra_states import make_mod  # noqa: E402

FPS = 30


def make_video(path, seconds, work, sound=True, index=True, colour=(40, 80, 160)):
    from PIL import Image, ImageDraw
    frames = os.path.join(work, "frames_" + os.path.basename(path))
    os.makedirs(frames, exist_ok=True)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for n in range(int(seconds * FPS)):
        im = Image.new("RGB", (480, 272), colour)
        d = ImageDraw.Draw(im)
        for i, bit in enumerate([(n >> b) & 1 for b in range(10)] + [1, 0]):
            d.rectangle([16 + 36 * i, 64, 16 + 36 * i + 31, 95],
                        fill=(255, 255, 255) if bit else (0, 0, 0))
        x = (n * 7) % 440
        d.rectangle([x, 8, x + 39, 47], fill=(220, 200, 40))
        im.save(os.path.join(frames, "%04d.png" % n))
    cmd = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-framerate", str(FPS),
           "-i", os.path.join(frames, "%04d.png")]
    if sound:
        wav = os.path.join(work, os.path.basename(path) + ".wav")
        rate = 44100
        with wave.open(wav, "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(rate)
            phase, out = 0.0, bytearray()
            for i in range(int(seconds * rate)):
                phase += 2 * math.pi * (400 + 150 * (i // rate)) / rate
                v = int(12000 * math.sin(phase))
                out += struct.pack("<hh", v, v)
            w.writeframes(bytes(out))
        cmd += ["-i", wav, "-c:a", "libvorbis", "-q:a", "4"]
    cmd += ["-c:v", "libvpx", "-pix_fmt", "yuv420p", "-b:v", "1500k", "-g", "30",
            "-auto-alt-ref", "0"]
    if index:
        subprocess.run(cmd + [path], check=True)
    else:
        # written to a pipe: ffmpeg cannot go back to add the seek index
        with open(path, "wb") as f:
            subprocess.run(cmd + ["-f", "webm", "pipe:1"], check=True, stdout=f)


def level_script(videos):
    """videos: list of (file, repeat, x, y, width, height) drawn over the level."""
    lines = ["void main()", "{",
             '    void screen = getglobalvar("screen");',
             "    if(screen == NULL())", "    {",
             '        screen = allocscreen(480, 272);',
             '        setglobalvar("screen", screen);',
             "        clearscreen(screen);"]
    for ch, (name, repeat, x, y, w, h) in enumerate(videos):
        lines += ['        int s%d = movie_load("data/videos/%s");' % (ch, name),
                  "        void p%d = movie_play(s%d, %d);" % (ch, ch, ch),
                  '        movie_set_property(p%d, openborconstant("MOVIE_PROPERTY_REPEAT"), %d);'
                  % (ch, repeat),
                  '        movie_set_property(p%d, openborconstant("MOVIE_PROPERTY_INTERRUPT"), 0);'
                  % ch]
        lines.append('        movie_set_property(p%d, openborconstant("MOVIE_PROPERTY_BLACK_FILTER"), 1);'
                     % ch)
        for prop, value in (("OFFSET_X", x), ("OFFSET_Y", y), ("WIDTH", w), ("HEIGHT", h)):
            if value:
                lines.append('        movie_set_property(p%d, openborconstant("MOVIE_PROPERTY_%s"), %d);'
                             % (ch, prop, value))
    lines.append("    }")
    for ch in range(len(videos)):
        lines += ['    if(movie_get_property(movie_get_channel_object(%d), '
                  'openborconstant("MOVIE_PROPERTY_ACTIVE")))' % ch,
                  "        movie_draw_to_screen(screen, %d);" % ch]
    lines += ["    drawscreen(screen, 0, 0, 100000);", "}"]
    return "\n".join(lines) + "\n"


def build(work, name, intro=None, noskip=1, level_videos=(), files=()):
    """intro: a video file shown before the title; level_videos: see above;
    files: (name, seconds, sound, index) to create under data/videos."""
    import make_test_mod as m
    from PIL import Image
    src = os.path.join(work, "src_" + name)
    make_mod(work, name, name + "\n", True)
    for f, seconds, sound, index in files:
        make_video(os.path.join(src, "data", "videos", f), seconds, work, sound, index)
    if intro:
        m.write(src + "/data/scenes/intro.txt", "video data/videos/%s 0 %d\n" % (intro, noskip))
    if level_videos:
        m.write(src + "/data/scripts/v.c", level_script(level_videos))
        level = open(src + "/data/levels/1.txt").read()
        level = level.replace("music data/music/remix.ogg\n", "")
        level = level.replace("updatescript data/scripts/u.c\n",
                              "updatescript data/scripts/u.c\nupdatedscript data/scripts/v.c\n")
        m.write(src + "/data/levels/1.txt", level)
    pak = os.path.join(work, name + ".pak")
    subprocess.run([sys.executable, os.path.join(HERE, "pak_write.py"), src, pak],
                   check=True, capture_output=True)
    return pak


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    build(out, "demo", intro="intro.webm",
          level_videos=[("loop.webm", 1, 0, 0, 0, 0), ("small.webm", 1, 240, 130, 240, 136)],
          files=[("intro.webm", 8, True, True), ("loop.webm", 3, True, True),
                 ("small.webm", 2.5, False, True)])
