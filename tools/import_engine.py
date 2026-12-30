#!/usr/bin/env python3
"""Import an upstream OpenBOR tag as an engine of the core.

Usage: tools/import_engine.py <tag> --base <engine> [--upstream <clone>]

  <tag>       a tag of DCurrent/openbor (v4456, 6175, v7142, ...); the
              engine is engines/<build>, <build> = the tag without "v"
  --base      the main engine whose libretro changes are carried over:
              4153 or 6391 for the v3.0 series, 7555 for v4.0; "auto"
              (default) tries the series' main engines and keeps the one
              with the fewest merge conflicts
  --upstream  a clone of https://github.com/DCurrent/openbor (default:
              ../upstream-openbor next to this checkout)

What it does:
  1. copies engine/ of <tag> to engines/<build> (android/ and ios/ left
     out, as for the other engines);
  2. every file the core changed in engines/<base> (against the upstream
     commit it was imported from) is merged into the tag's file with a
     three-way merge (git merge-file): the tag's changes and the core's
     LIBRETRO changes together; a conflicting hunk takes the tag's side (the
     core's lines there are dropped) and is listed; the exit status is 1;
  3. copies engines/<base>/libretro/ and version.h, renamed for <build>;
     engine.mk keeps the base's sources that exist in the tag and adds the
     tag's own game / script / openborscript sources (from its Makefile).

The engine is then an "extra" engine (docs: README.md, "Extra engines"):
add it to tools/engines_extra.txt and run tools/gen_engine_table.py.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# the upstream commit each main engine was imported from
BASE_COMMIT = {
    '3711': '6ec17fa411b237f789c910e1234a33a618ab236d',
    '4153': '4a276c8b81fe0fc96d0f98b0e535da802c7417f7',
    '6391': 'v6391',
    '7555': 'b1676f97',
    '7735': 'f64d63c2fc4e0c6e8993a58fbce1816502fff63a',
}
SKIP_TOP = ('android', 'ios')


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, **kw)


def extract(upstream, rev, dest):
    """engine/ of `rev` into dest (without android/, ios/)."""
    os.makedirs(dest, exist_ok=True)
    tar = subprocess.run(['git', '-C', upstream, 'archive', rev, 'engine'], check=True,
                         stdout=subprocess.PIPE).stdout
    tmp = tempfile.mkdtemp()
    subprocess.run(['tar', '-x', '-C', tmp], input=tar, check=True)
    src = os.path.join(tmp, 'engine')
    for n in os.listdir(src):
        if n in SKIP_TOP:
            continue
        s = os.path.join(src, n)
        d = os.path.join(dest, n)
        if os.path.isdir(s):
            shutil.copytree(s, d)
        else:
            shutil.copy2(s, d)
    shutil.rmtree(tmp)


def files(d):
    out = []
    for r, _, fs in os.walk(d):
        for f in fs:
            out.append(os.path.relpath(os.path.join(r, f), d))
    return out


def same(a, b):
    with open(a, 'rb') as fa, open(b, 'rb') as fb:
        return fa.read() == fb.read()


PATHBUF_DEFS = '''
// Path buffers that hold absolute save paths. The libretro save directory
// can be long, so they are enlarged there.
#ifdef LIBRETRO
#define OB_PATHBUF128 1024
#define OB_PATHBUF256 1024
#else
#define OB_PATHBUF128 128
#define OB_PATHBUF256 256
#endif
'''


def pathbuf(eng):
    n = 0
    for f in ('openbor.c', 'openborscript.c'):
        p = os.path.join(eng, f)
        if not os.path.exists(p):
            continue
        t = open(p, errors='surrogateescape').read()
        t2, k = re.subn(r'char (path|tmpname)\[(128|256)\] = \{""\};', r'char \1[OB_PATHBUF\2] = {""};', t)
        if k:
            open(p, 'w', errors='surrogateescape').write(t2)
            n += k
    g = os.path.join(eng, 'source', 'globals.h')
    t = open(g, errors='surrogateescape').read()
    if n and 'OB_PATHBUF256' not in t:
        t = t.replace('#define\t\texit', PATHBUF_DEFS.lstrip('\n') + '\n#define\t\texit', 1) \
            if '#define\t\texit' in t else t + PATHBUF_DEFS
        open(g, 'w', errors='surrogateescape').write(t)
    return n


CONFLICT_RE = re.compile(r'^<<<<<<< [^\n]*\n(.*?)^=======\n.*?^>>>>>>> [^\n]*\n', re.S | re.M)

KEYS_BLOCK = '''#ifdef LIBRETRO
    /* libretro: buttons are remapped in the frontend, so every player
     * always uses the RetroPad layout (bindings saved by an older
     * configuration are replaced); rumble and gamma are core options. */
    for(p = 0; p < 4; p++)
    {
        CONTROL_SET_DEFAULT_KEYS(savedata.keys[p], p);
%s    }
    savedata.gamma = 0;
#endif
'''

COLLISION_FIX = '''#ifdef LIBRETRO
    // Upstream bug: the list is filled with max_collisons (default 2)
    // pointers by addframe() but was allocated for one.
    alloc_size = sizeof(*result) * (max_collisons > 0 ? max_collisons : 1);
#else
    alloc_size = sizeof(*result);
#endif'''

UTILS_INC = '''#ifdef LIBRETRO
#include "libretroport.h"
#include "savepng.h"
#endif

'''


def resolve(path):
    """Conflicts: the tag's side; the core's essential changes are then
    re-applied by ensure() (the rest, e.g. the control menu's rumble entry,
    is hidden under LIBRETRO anyway)."""
    t = open(path, errors='surrogateescape').read()
    t, n = CONFLICT_RE.subn(lambda m: m.group(1), t)
    open(path, 'w', errors='surrogateescape').write(t)
    return n


TICKS_FIX = '''#ifdef LIBRETRO
    // The libretro engine clock only advances when a frame is presented, so
    // pace the loading screen with the wall clock instead.
    unsigned int ticks = libretro_realtime_ms();
#else
    unsigned int ticks = timer_gettick();
#endif'''


def ensure(eng, core_base):
    """Re-apply the essential LIBRETRO changes where a conflict dropped
    them; returns the list of the ones still missing."""
    ob = os.path.join(eng, 'openbor.c')
    t = open(ob, errors='surrogateescape').read()
    if 'CONTROL_SET_DEFAULT_KEYS' not in t:
        rumble = '        savedata.joyrumble[p] = 1;\n' if 'joyrumble' in t else ''
        t = re.sub(r'(\n)([ \t]*for\(p = 0; p < (?:4|MAX_PLAYERS); p\+\+\)\s*\{\s*'
                   r'control_setkey\(playercontrolpointers\[p\], FLAG_ESC)',
                   lambda m: m.group(1) + KEYS_BLOCK % rumble + m.group(2), t, count=1)
    if 'max_collisons' in t and 'Upstream bug: the list is filled' not in t:
        t = re.sub(r'(s_collision_(?:attack|body) \*\*result;\s*size_t\s+alloc_size;\s*'
                   r'// Get amount of memory we\'ll need\.\s*)alloc_size = sizeof\(\*result\);',
                   lambda m: m.group(1) + COLLISION_FIX, t)
    # builds whose savedata has no rumble flag (joyrumble came later)
    oh = os.path.join(eng, 'openbor.h')
    if os.path.exists(oh) and 'joyrumble' not in open(oh, errors='surrogateescape').read():
        t = t.replace('        savedata.joyrumble[p] = 1;\n', '')
    # the control options entry: hidden under LIBRETRO everywhere it is used
    if '#ifndef LIBRETRO /* buttons are configured in the frontend */' in t:
        lines, out, k = t.split('\n'), [], 0
        while k < len(lines):
            l = lines[k]
            if 'CONTROL_OPTION' in l and 'CONTROL_OPTION,' not in l and \
                    not (out and out[-1].strip() == '#ifndef LIBRETRO'):
                out += ['#ifndef LIBRETRO', l, '#endif']
            else:
                out.append(l)
            k += 1
        t = '\n'.join(out)
    if 'libretro_realtime_ms' not in t:
        t = re.sub(r'(int text_y = s->text_position\.y \+ videomodes\.vShift;\n)'
                   r'    unsigned int ticks = timer_gettick\(\);', lambda m: m.group(1) + TICKS_FIX, t, count=1)
    open(ob, 'w', errors='surrogateescape').write(t)
    sm = os.path.join(eng, 'source', 'gamelib', 'soundmix.c')
    m = open(sm, errors='surrogateescape').read()
    if '!LIBRETRO' not in m:
        m = m.replace('#if WIN || LINUX || DARWIN || SYMBIAN\n', '#if (WIN || LINUX || DARWIN || SYMBIAN) && !LIBRETRO\n', 1)
        open(sm, 'w', errors='surrogateescape').write(m)
    ut = os.path.join(eng, 'source', 'utils.c')
    u = open(ut, errors='surrogateescape').read()
    if '"libretroport.h"' not in u:
        k = u.find('#ifdef WIN\n#define MKDIR')
        if k < 0:
            k = u.find('#ifdef WIN')
        u = u[:k] + UTILS_INC + u[k:]
        open(ut, 'w', errors='surrogateescape').write(u)
    need = [('openbor.c', 'CONTROL_SET_DEFAULT_KEYS'), ('openbor.c', 'libretro_realtime_ms'),
            ('openbor.c', 'libretro_shutdown_message'), ('openbor.c', 'libretro_unloading'),
            ('source/utils.c', '"libretroport.h"'), ('source/utils.c', 'libretro_root_path'),
            ('source/globals.h', '"libretroport.h"'), ('source/gamelib/packfile.c', 'PACKMAGIC_SORX'),
            ('source/gamelib/soundmix.c', '!LIBRETRO')]
    # only the changes the base engine has (the v4.0 ones leave packfile.c
    # and soundmix.c alone)
    need = [(f, k) for f, k in need
            if k in open(os.path.join(core_base, f), errors='surrogateescape').read()]
    return [f + ': ' + k for f, k in need
            if k not in open(os.path.join(eng, f), errors='surrogateescape').read()]


def glue_compat(eng):
    """The base's glue against the tag's API: MAX_FILENAME_LEN (defined by
    the engine from some builds on), control_rumble(port, [ratio,] msec)."""
    lp = os.path.join(eng, 'libretro', 'libretroport.h')
    t = open(lp).read()
    guard = ''.join('#ifndef %s\n#define %s 1024\n#endif\n' % (k, k) for k in ('MAX_FILENAME_LEN', 'MAX_BUFFER_LEN')
                    if '#ifndef %s' % k not in t)
    if guard:
        t = re.sub(r'#define (MAX_FILENAME_LEN|MAX_BUFFER_LEN) 1024\n', '', t)
        t = t.replace('#include "globals.h"\n', '#include "globals.h"\n\n/* older builds do not define them */\n'
                      + guard, 1)
        open(lp, 'w').write(t)
    ob = open(os.path.join(eng, 'openbor.c'), errors='surrogateescape').read()
    # builds 6291 ... 6325 name it shutdown() without the borShutdown macro
    hdrs = ''.join(open(os.path.join(eng, h), errors='surrogateescape').read()
                   for h in ('source/globals.h', 'openbor.h') if os.path.exists(os.path.join(eng, h)))
    if re.search(r'^void shutdown\(', ob, re.M) and not re.search(r'define\s+shutdown\s+borShutdown', hdrs):
        gp = os.path.join(eng, 'libretro', 'glue.c')
        g = open(gp).read()
        if '#define borShutdown shutdown' not in g:
            g = g.replace('void borShutdown(int status, char *msg, ...);',
                          '/* this build names it shutdown() */\n#define borShutdown shutdown\n'
                          'void borShutdown(int status, char *msg, ...);', 1)
            open(gp, 'w').write(g)
    m = re.search(r'control_rumble\(([^;]*)\);', ob)
    if m:
        depth, commas = 0, 0
        for ch in m.group(1):
            depth += ch == '('
            depth -= ch == ')'
            commas += ch == ',' and depth == 0
        for f in ('control.c', 'control.h'):
            p = os.path.join(eng, 'libretro', f)
            c = open(p).read()
            if commas == 1:
                c = c.replace('control_rumble(int port, int ratio, int msec)', 'control_rumble(int port, int msec)')
                c = c.replace('    (void)ratio;\n', '')
            open(p, 'w').write(c)


def tag_sources(eng):
    """Game, script and openborscript sources of the tag's own Makefile."""
    mk = open(os.path.join(eng, 'Makefile'), errors='replace').read()
    objs = re.findall(r'(source/(?:gamelib|scriptlib|openborscript|preprocessorlib|ramlib|randlib|pnglib|'
                      r'adpcmlib)/[\w]+)\.o', mk)
    return [o + '.c' for o in objs if os.path.exists(os.path.join(eng, o + '.c'))]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('tag')
    ap.add_argument('--base', default='auto', choices=sorted(BASE_COMMIT) + ['auto'])
    ap.add_argument('--dry', action='store_true', help=argparse.SUPPRESS)
    ap.add_argument('--upstream', default=os.path.join(os.path.dirname(ROOT), 'upstream-openbor'))
    a = ap.parse_args()
    if a.base != 'auto':
        return import_one(a.tag, a.base, a.upstream, False)
    build = a.tag.lstrip('v')
    cands = ['7555', '7735'] if int(build) >= 7000 else ['4153', '6391']
    best = None
    for b in cands:
        n = import_one(a.tag, b, a.upstream, True)
        print('  base %s: %d conflicts' % (b, n))
        if best is None or n < best[1]:
            best = (b, n)
    return import_one(a.tag, best[0], a.upstream, False)


class A:
    pass


def import_one(tag, base, upstream, dry):
    a = A()
    a.tag, a.upstream = tag, upstream
    build = a.tag.lstrip('v')
    eng = os.path.join(ROOT, 'engines', build)
    core_base = os.path.join(ROOT, 'engines', base)
    if dry:
        eng = tempfile.mkdtemp() + '/e'
    elif os.path.exists(eng):
        sys.exit('engines/%s exists' % build)
    date = subprocess.run(['git', '-C', a.upstream, 'log', '-1', '--format=%cs', a.tag], check=True,
                          stdout=subprocess.PIPE, text=True).stdout.strip()
    extract(a.upstream, a.tag, eng)
    up_base = tempfile.mkdtemp()
    extract(a.upstream, BASE_COMMIT[base], up_base)

    conflicts, merged, missing = [], [], []
    for rel in sorted(files(core_base)):
        if rel.startswith('libretro' + os.sep) or rel == 'version.h' or rel.split(os.sep)[0] in SKIP_TOP:
            continue
        cb = os.path.join(core_base, rel)
        ub = os.path.join(up_base, rel)
        if os.path.exists(ub) and same(cb, ub):
            continue                                  # not changed by the core
        t = os.path.join(eng, rel)
        if not os.path.exists(t):
            missing.append(rel)
            continue
        if not os.path.exists(ub):
            missing.append(rel + ' (not in the base commit)')
            continue
        r = subprocess.run(['git', 'merge-file', '-L', 'tag ' + a.tag, '-L', 'upstream ' + base,
                            '-L', 'core ' + base, t, ub, cb])
        if r.returncode:
            conflicts.append('%s (%d hunks, tag side kept)' % (rel, resolve(t)))
        else:
            merged.append(rel)
    lacking = ensure(eng, core_base)

    # save-path buffers enlarged under LIBRETRO (as engines/3711, 4153: the
    # frontend's save directory can be long); harmless where already larger
    pathbuf(eng)
    if dry:
        shutil.rmtree(os.path.dirname(eng))
        shutil.rmtree(up_base)
        return len(conflicts) + 10 * len(lacking)
    # the libretro glue and version.h, renamed for this build
    shutil.copytree(os.path.join(core_base, 'libretro'), os.path.join(eng, 'libretro'))
    shutil.copy2(os.path.join(core_base, 'version.h'), os.path.join(eng, 'version.h'))
    glue_compat(eng)
    mkp = os.path.join(eng, 'libretro', 'engine.mk')
    mk = open(mkp).read()
    series = '4.0' if int(build) >= 7000 else '3.0'
    mk = re.sub(r'^# .*\n', '# OpenBOR v%s Build %s (DCurrent/openbor tag %s, %s), extra engine\n'
                % (series, build, a.tag, date), mk, count=1)
    mk = mk.replace('E%s' % base, 'E%s' % build).replace('ENGINE_%s_' % base, 'ENGINE_%s_' % build)
    mk = mk.replace('engines/%s' % base, 'engines/%s' % build)
    mk = re.sub(r'(ENGINE_%s_NAME\s*:=).*' % build, r'\1 v%s Build %s' % (series, build), mk)
    # sources: the base's that exist here, plus the tag's own
    lines = mk.split('\n')
    keep, dropped = [], []
    for l in lines:
        m = re.match(r'\s*\$\(E%s\)/(\S+\.c)' % build, l)
        if m and not os.path.exists(os.path.join(eng, m.group(1))):
            dropped.append(m.group(1))
            continue
        keep.append(l)
    mk = '\n'.join(keep)
    listed = set(re.findall(r'\$\(E%s\)/(\S+\.c)' % build, mk))
    # sources new in the tag (not in the base's upstream tree: the base may
    # leave some out on purpose, e.g. gamelib/filters.c)
    added = [s for s in tag_sources(eng) if s not in listed and not os.path.exists(os.path.join(up_base, s))]
    if added:
        mk = mk.replace('\t$(E%s)/libretro/glue.c' % build,
                        ''.join('\t$(E%s)/%s \\\n' % (build, s) for s in added) +
                        '\t$(E%s)/libretro/glue.c' % build)
    # include paths of the base that the tag does not have
    mk = '\n'.join(l for l in mk.split('\n')
                   if not (re.match(r'\s*-I\$\(E%s\)/(\S+)' % build, l) and
                           not os.path.isdir(os.path.join(eng, re.match(r'\s*-I\$\(E%s\)/(\S+?)\s*\\?$' % build,
                                                                         l).group(1)))))
    open(mkp, 'w').write(mk)
    shutil.rmtree(up_base)

    print('engines/%s from %s (%s), libretro changes of engines/%s' % (build, a.tag, date, base))
    for rel in merged:
        print('  merged    %s' % rel)
    for rel in conflicts:
        print('  conflict  %s' % rel)
    for k in lacking:
        print('  MISSING LIBRETRO CHANGE  %s' % k)
    for rel in missing:
        print('  missing   %s' % rel)
    for s in dropped:
        print('  dropped source %s' % s)
    for s in added:
        print('  added source   %s' % s)
    # any conflict or missing change makes the import fail (exit status 1)
    return len(conflicts) + len(lacking)


if __name__ == '__main__':
    sys.exit(1 if main() else 0)
