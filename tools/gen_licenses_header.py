#!/usr/bin/env python3
"""Generate common/fb_licenses_text.h from LICENSES.txt.

Usage: python3 tools/gen_licenses_header.py
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    data = (ROOT / "LICENSES.txt").read_bytes()
    lines = []
    line = ""
    for b in data:
        if b == 10:
            lines.append(line + "\\n")
            line = ""
        elif b == 13:
            continue
        elif b == 34:
            line += '\\"'
        elif b == 92:
            line += "\\\\"
        elif 32 <= b < 127:
            line += chr(b)
        else:
            line += "\\%03o" % b
    if line:
        lines.append(line)
    out = ["/* Generated from LICENSES.txt by tools/gen_licenses_header.py: do not edit. */",
           "#ifndef FB_LICENSES_TEXT_H", "#define FB_LICENSES_TEXT_H", "",
           "static const char fb_licenses_text_data[] ="]
    for item in lines:
        while len(item) > 160:
            out.append('    "' + item[:160] + '"')
            item = item[160:]
        out.append('    "' + item + '"')
    out += ["    ;", "", "#endif", ""]
    (ROOT / "common" / "fb_licenses_text.h").write_text("\n".join(out), encoding="ascii", newline="\n")
    print("common/fb_licenses_text.h: %d lines" % len(lines))


if __name__ == "__main__":
    main()
