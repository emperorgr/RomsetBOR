#!/usr/bin/env python3
"""Pack a folder into an OpenBOR .pak (packfile.c's PACK format).

Usage: test/pak_write.py <dir> <out.pak>

  "PACK", version 0, the files' bytes, then the table: per file
  pns_len (12 + name + NUL), filestart, filesize, name; the last 4 bytes
  are the table's offset. Names are the paths under <dir> ("data/...").
"""
import os
import struct
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1:]
    names = []
    for r, _, fs in os.walk(src):
        for f in sorted(fs):
            names.append(os.path.relpath(os.path.join(r, f), src).replace(os.sep, '/'))
    names.sort()
    with open(out, 'wb') as o:
        o.write(b'PACK' + struct.pack('<I', 0))
        table = []
        for n in names:
            data = open(os.path.join(src, n), 'rb').read()
            table.append((n, o.tell(), len(data)))
            o.write(data)
        start = o.tell()
        for n, pos, size in table:
            b = n.encode() + b'\0'
            o.write(struct.pack('<III', 12 + len(b), pos, size) + b)
        o.write(struct.pack('<I', start))
    print('%s: %d files' % (out, len(names)))


if __name__ == '__main__':
    main()
