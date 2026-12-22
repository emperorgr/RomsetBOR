#!/usr/bin/env python3
"""Portable document text helper for RomsetBOR --extract-info.

Uses only the Python standard library.  Supported inputs:
  .html/.htm  HTML information / move-list pages
  .rtf        Rich Text Format manuals
  .docx       Word documents (OOXML)
  .pdf        PDF text extraction (Flate, object streams, ToUnicode CMaps)
              plus OCR of scanned page images through the local Tesseract
  other       extensionless / plain text fallback

Usage:
  gameinfo_doc_helper.py <file> [tesseract.exe] [tessdata_dir] [langs]

Prints UTF-8 text to stdout.  Diagnostic / skip reasons go to stderr.
Never modifies the input file.
"""

import os
import re
import sys
import zlib
import html
import zipfile
import tempfile
import subprocess
import shutil
import xml.etree.ElementTree as ET


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

def decode_bytes(raw, encodings=("utf-8-sig", "utf-16", "cp1252", "latin-1")):
    for enc in encodings:
        try:
            return raw.decode(enc)
        except Exception:
            continue
    return raw.decode("latin-1", "replace")


def norm_newlines(s):
    s = s.replace("\r\n", "\n").replace("\r", "\n")
    # tidy common no-break / replacement chars
    s = s.replace("\u00a0", " ").replace("\u200b", "")
    return s


def fallback_find_tesseract():
    cands = []
    for env in ("ROMSETBOR_TESSERACT", "TESSERACT_CMD"):
        v = os.environ.get(env)
        if v:
            cands.append(v)
    here = os.path.dirname(os.path.abspath(__file__))
    cands += [
        os.path.join(here, "tesseract", "tesseract.exe"),
        os.path.join(here, "tesseract", "bin", "tesseract.exe"),
        r"C:\Program Files\Tesseract-OCR\tesseract.exe",
    ]
    for c in cands:
        if c and os.path.isfile(c):
            d = os.path.join(os.path.dirname(c), "tessdata")
            if not os.path.isdir(d):
                d = ""
            return c, d
    w = shutil.which("tesseract")
    if w:
        return w, ""
    return "", ""


# ---------------------------------------------------------------------------
# HTML
# ---------------------------------------------------------------------------

ARROW_FILES = {
    "arrow_up": "U",
    "arrow_down": "D",
    "arrow_left": "B",
    "arrow_right": "F",
    "arrow_dright": "D F",
    "arrow_downright": "D F",
    "arrow_dleft": "D B",
    "arrow_downleft": "D B",
    "arrow_upright": "U F",
    "arrow_upleft": "U B",
    "arrow_back": "B",
    "arrow_forward": "F",
}


def html_to_text(raw):
    text = decode_bytes(raw)
    text = re.sub(r"(?is)<!--.*?-->", " ", text)
    text = re.sub(r"(?is)<(script|style|head|noscript)\b[^>]*>.*?</\1\s*>", " ", text)
    # img tags first: derive direction token from arrow filenames
    def img_repl(m):
        tag = m.group(0)
        sm = re.search(r'(?is)\bsrc\s*=\s*["\']?([^"\'\s>]+)', tag)
        if not sm:
            return " "
        src = sm.group(1).replace("\\", "/")
        base = os.path.basename(src).lower()
        stem = os.path.splitext(base)[0]
        for k, v in ARROW_FILES.items():
            if stem == k or stem.startswith(k):
                return " %s " % v
        alt = re.search(r'(?is)\balt\s*=\s*["\']([^"\']*)', tag)
        if alt:
            a = alt.group(1).strip().lower()
            if a in ("up", "down", "left", "right"):
                # alt is unreliable in some pages; only use when no arrow name
                pass
        return " "

    text = re.sub(r"(?is)<img\b[^>]*>", img_repl, text)
    # headings: keep h4 as character heading with a colon marker
    def head_repl(m):
        tag = m.group(1).lower()
        inner = re.sub(r"(?is)<[^>]+>", " ", m.group(2))
        inner = html.unescape(inner)
        inner = re.sub(r"\s+", " ", inner).strip()
        if not inner:
            return "\n"
        if tag == "h4":
            inner = inner.rstrip(":")
            return "\n%s:\n" % inner
        return "\n%s\n" % inner

    text = re.sub(r"(?is)<(h[1-6])\b[^>]*>(.*?)</\1\s*>", head_repl, text)
    # block / table separators
    text = re.sub(r"(?is)<\s*br\s*/?\s*>", "\n", text)
    text = re.sub(r"(?is)</\s*(p|div|li|tr|ul|ol|table|section|article|center)\s*>", "\n", text)
    text = re.sub(r"(?is)<\s*/?\s*(td|th)\b[^>]*>", "\t", text)
    text = re.sub(r"(?is)<[^>]+>", " ", text)
    text = html.unescape(text)
    text = norm_newlines(text)
    lines = []
    for ln in text.split("\n"):
        ln = ln.replace("\u00a0", " ")
        # keep tabs only as column separators; collapse other whitespace
        cols = ln.split("\t")
        cols = [re.sub(r"[ \t]+", " ", c).strip() for c in cols]
        ln = "\t".join(c for c in cols)
        ln = ln.rstrip("\t")
        if ln.strip():
            lines.append(ln.rstrip())
    return "\n".join(lines) + ("\n" if lines else "")


# ---------------------------------------------------------------------------
# RTF
# ---------------------------------------------------------------------------

RTF_SKIP_DESTS = {
    "fonttbl", "colortbl", "stylesheet", "info", "pict", "object", "objdata",
    "generator", "listtable", "listoverridetable", "revtbl", "rsidtbl",
    "filetbl", "themedata", "colorschememapping", "latentstyles",
    "datastore", "xmlnstbl", "mmathPr", "fldinst", "header", "footer",
    "headerl", "headerr", "footerl", "footerr", "footnote", "annotation",
    "bkmkstart", "bkmkend", "pntext", "pn",
}


def rtf_to_text(raw):
    # first decode bytes as latin1 so \'hh stays visible; group content is ASCII
    s = raw.decode("latin-1")
    out = []
    # stack entries: [skip, uc]
    stack = [[False, 1]]
    pending_skip_group = False
    i = 0
    n = len(s)
    skip_chars = 0
    while i < n:
        ch = s[i]
        if ch == "{":
            st = stack[-1]
            new_skip = st[0] or pending_skip_group
            stack.append([new_skip, st[1]])
            pending_skip_group = False
            skip_chars = 0
            i += 1
            continue
        if ch == "}":
            if len(stack) > 1:
                stack.pop()
            pending_skip_group = False
            skip_chars = 0
            i += 1
            continue
        if ch == "\\":
            if i + 1 >= n:
                break
            nxt = s[i + 1]
            if nxt == "*":
                pending_skip_group = True
                stack[-1][0] = True
                i += 2
                continue
            if nxt == "'":
                hexs = s[i + 2:i + 4]
                i += 4
                if skip_chars > 0:
                    skip_chars -= 1
                    continue
                if not stack[-1][0] and len(hexs) == 2:
                    try:
                        b = int(hexs, 16)
                        out.append(bytes([b]).decode("cp1252", "replace"))
                    except Exception:
                        pass
                continue
            if nxt in "\\{}~-_":
                i += 2
                if skip_chars > 0:
                    skip_chars -= 1
                    continue
                if stack[-1][0]:
                    continue
                if nxt in "\\{}":
                    out.append(nxt)
                elif nxt == "~":
                    out.append(" ")
                elif nxt == "_":
                    out.append("-")
                continue
            if nxt == "\n" or nxt == "\r":
                i += 2
                continue
            m = re.match(r"\\([a-zA-Z]+)(-?\d+)? ?", s[i:])
            if not m:
                i += 1
                continue
            word = m.group(1)
            arg = m.group(2)
            i += m.end()
            if word in RTF_SKIP_DESTS:
                pending_skip_group = True
                stack[-1][0] = True
                continue
            if word == "uc" and arg:
                try:
                    stack[-1][1] = max(0, int(arg))
                except Exception:
                    pass
                continue
            if stack[-1][0]:
                continue
            if word in ("par", "line", "sect", "page"):
                out.append("\n")
            elif word == "tab":
                out.append("\t")
            elif word == "emdash":
                out.append("\u2014")
            elif word == "endash":
                out.append("\u2013")
            elif word == "bullet":
                out.append("\u2022")
            elif word == "u" and arg:
                try:
                    cp = int(arg)
                    if cp < 0:
                        cp += 65536
                    out.append(chr(cp))
                    skip_chars = stack[-1][1]
                except Exception:
                    pass
            continue
        if ch in "\r\n":
            i += 1
            continue
        i += 1
        if skip_chars > 0:
            skip_chars -= 1
            continue
        if stack[-1][0]:
            continue
        out.append(ch)
    txt = norm_newlines("".join(out))
    # cleanup whitespace
    lines = []
    for ln in txt.split("\n"):
        cols = [re.sub(r"[ ]+", " ", c).strip(" \t") for c in ln.split("\t")]
        ln = "\t".join(cols).rstrip("\t")
        if ln.strip():
            lines.append(ln.rstrip())
    return "\n".join(lines) + ("\n" if lines else "")


# ---------------------------------------------------------------------------
# DOCX
# ---------------------------------------------------------------------------

def docx_local(tag):
    return tag.rsplit("}", 1)[-1]


def docx_to_text(path):
    try:
        z = zipfile.ZipFile(path)
    except Exception as e:
        sys.stderr.write("docx open failed: %s\n" % e)
        return ""
    names = z.namelist()
    parts = []
    if "word/document.xml" in names:
        parts.append("word/document.xml")
    for n in names:
        if re.match(r"word/(header|footer)\d*\.xml$", n):
            parts.append(n)
    out_lines = []
    for part in parts:
        try:
            root = ET.fromstring(z.read(part))
        except Exception:
            continue
        def walk(el):
            tag = docx_local(el.tag)
            if tag == "p":
                chunks = []
                for node in el.iter():
                    t = docx_local(node.tag)
                    if t == "t" and node.text:
                        chunks.append(node.text)
                    elif t == "tab":
                        chunks.append("\t")
                    elif t in ("br", "cr"):
                        chunks.append("\n")
                txt = "".join(chunks).strip()
                if txt:
                    out_lines.append(txt)
                return
            if tag == "tbl":
                for tr in el:
                    if docx_local(tr.tag) != "tr":
                        continue
                    cells = []
                    for tc in tr:
                        if docx_local(tc.tag) != "tc":
                            continue
                        cps = []
                        for p in tc.iter():
                            if docx_local(p.tag) == "p":
                                chunks = []
                                for node in p.iter():
                                    t = docx_local(node.tag)
                                    if t == "t" and node.text:
                                        chunks.append(node.text)
                                    elif t == "tab":
                                        chunks.append("\t")
                                cps.append("".join(chunks).strip())
                        cells.append(" ".join(x for x in cps if x))
                    if any(cells):
                        out_lines.append("\t".join(cells))
                return
            for c in el:
                walk(c)
        walk(root)
    txt = norm_newlines("\n".join(out_lines))
    return txt + ("\n" if txt else "")


# ---------------------------------------------------------------------------
# minimal PDF parser + text extraction + OCR of scanned page images
# ---------------------------------------------------------------------------

class PDFRef(tuple):
    pass


class PDFName(str):
    pass


class PDFStream(object):
    def __init__(self, raw, dictionary):
        self.raw = raw
        self.dict = dictionary


class PDFParser(object):
    def __init__(self, data):
        self.data = data
        self.raw_objs = {}   # num -> raw body bytes
        self.streams = {}    # num -> raw stream bytes
        self.dicts = {}      # num -> parsed object
        self._scan_objects()
        self._expand_objstm()

    # ---- low level object scanner ----
    def _scan_objects(self):
        data = self.data
        pat = re.compile(rb"(?<![0-9])(\d+)\s+(\d+)\s+obj\b")
        skip_until = 0
        for m in pat.finditer(data):
            if m.start() < skip_until:
                continue
            num = int(m.group(1))
            pos = m.end()
            # locate stream or endobj
            sm = re.search(rb"(?s)\b(stream|endobj)\b", data[pos:])
            if not sm:
                continue
            kw = sm.group(1)
            kw_start = pos + sm.start()
            if kw == b"endobj":
                body = data[pos:kw_start].strip()
                self.raw_objs[num] = body
                skip_until = pos + sm.end()
                continue
            dict_bytes = data[pos:kw_start].strip()
            # skip EOL after 'stream'
            sp = pos + sm.end()
            if sp < len(data) and data[sp:sp + 2] == b"\r\n":
                sp += 2
            elif sp < len(data) and data[sp:sp + 1] in (b"\n", b"\r"):
                sp += 1
            # stream length (only use a direct integer; refs fall back to endstream)
            length = None
            lm = re.search(rb"/Length\s+(\d+)(?:\s+(\d+)\s+R)?", dict_bytes)
            if lm and lm.group(2) is None:
                length = int(lm.group(1))
            if length is not None and sp + length <= len(data):
                stream = data[sp:sp + length]
                after = sp + length
            else:
                em = data.find(b"endstream", sp)
                if em < 0:
                    em = len(data)
                stream = data[sp:em]
                if stream.endswith(b"\r\n"):
                    stream = stream[:-2]
                elif stream.endswith(b"\n") or stream.endswith(b"\r"):
                    stream = stream[:-1]
                after = em
            self.streams[num] = stream
            self.raw_objs[num] = dict_bytes
            eo = data.find(b"endobj", after)
            skip_until = (eo + 6) if eo >= 0 else len(data)
            # the regex may have skipped some next object starts inside skipped range; we
            # will still parse them if outside skip_until

    def _parse_value(self, buf, pos=0):
        n = len(buf)
        def skip_ws(p):
            while p < n:
                c = buf[p:p+1]
                if c in b" \t\r\n\f\x00":
                    p += 1
                elif c == b"%":
                    while p < n and buf[p:p+1] not in (b"\r", b"\n"):
                        p += 1
                else:
                    break
            return p
        def parse(p):
            p = skip_ws(p)
            if p >= n:
                return None, p
            c = buf[p:p+1]
            if c == b"<" and buf[p:p+2] == b"<<":
                p += 2
                d = {}
                while p < n:
                    p = skip_ws(p)
                    if buf[p:p+2] == b">>":
                        return d, p + 2
                    if buf[p:p+1] != b"/":
                        # malformed; skip token
                        p += 1
                        continue
                    key, p = parse(p)
                    if not isinstance(key, PDFName):
                        break
                    val, p = parse(p)
                    d[str(key)] = val
                return d, p
            if c == b"[":
                p += 1
                arr = []
                while p < n:
                    p = skip_ws(p)
                    if buf[p:p+1] == b"]":
                        return arr, p + 1
                    val, p2 = parse(p)
                    if p2 == p:
                        p += 1
                        continue
                    p = p2
                    arr.append(val)
                return arr, p
            if c == b"(":
                p += 1
                depth = 1
                out = bytearray()
                while p < n and depth > 0:
                    b = buf[p]
                    if b == 0x5c:  # backslash
                        p += 1
                        if p >= n:
                            break
                        esc = buf[p]
                        mp = {ord('n'): 10, ord('r'): 13, ord('t'): 9, ord('b'): 8, ord('f'): 12}
                        if esc in mp:
                            out.append(mp[esc]); p += 1
                        elif esc in (ord('('), ord(')'), ord('\\')):
                            out.append(esc); p += 1
                        elif 48 <= esc <= 55:
                            octs = bytes([esc])
                            p += 1
                            for _ in range(2):
                                if p < n and 48 <= buf[p] <= 55:
                                    octs += bytes([buf[p]]); p += 1
                                else:
                                    break
                            out.append(int(octs, 8) & 0xff)
                        elif esc in (10, 13):
                            p += 1
                            if esc == 13 and p < n and buf[p] == 10:
                                p += 1
                        else:
                            out.append(esc); p += 1
                    elif b == ord('('):
                        depth += 1; out.append(b); p += 1
                    elif b == ord(')'):
                        depth -= 1
                        if depth > 0:
                            out.append(b)
                        p += 1
                    else:
                        out.append(b); p += 1
                return bytes(out), p
            if c == b"<":
                p += 1
                hexs = bytearray()
                while p < n and buf[p:p+1] != b">":
                    ch = buf[p:p+1]
                    if ch in b"0123456789abcdefABCDEF":
                        hexs += ch
                    p += 1
                p += 1
                if len(hexs) % 2:
                    hexs += b"0"
                try:
                    return bytes.fromhex(hexs.decode("ascii")), p
                except Exception:
                    return b"", p
            if c == b"/":
                p += 1
                start = p
                while p < n and buf[p] not in b" \t\r\n\f\x00()<>[]{}/%":
                    p += 1
                name = buf[start:p].decode("latin-1", "replace")
                # decode #xx
                name = re.sub(r"#([0-9a-fA-F]{2})", lambda mm: chr(int(mm.group(1), 16)), name)
                return PDFName(name), p
            if c == b"+" or c == b"-" or c == b"." or (48 <= buf[p] <= 57):
                m = re.match(rb"[+-]?(?:\d+\.?\d*|\.\d+)", buf[p:])
                if m:
                    tok = m.group(0)
                    p += m.end()
                    val = float(tok) if b"." in tok else int(tok)
                    # possible indirect reference: int int R
                    save = p
                    p2 = skip_ws(p)
                    m2 = re.match(rb"(\d+)\s+R\b", buf[p2:])
                    if isinstance(val, int) and m2:
                        return PDFRef((val, int(m2.group(1)))), p2 + m2.end()
                    return val, save
            # keyword
            m = re.match(rb"[A-Za-z]+", buf[p:])
            if m:
                w = m.group(0)
                p += m.end()
                if w == b"true":
                    return True, p
                if w == b"false":
                    return False, p
                if w == b"null":
                    return None, p
                return w.decode("latin-1"), p
            return None, p + 1
        val, _ = parse(pos)
        return val

    def _expand_objstm(self):
        nums = list(self.raw_objs.keys())
        additions = {}
        for num in nums:
            try:
                d = self.dict(num)
            except Exception:
                continue
            if not isinstance(d, dict):
                continue
            typ = d.get("Type")
            if typ != "ObjStm" and not (isinstance(typ, PDFName) and str(typ) == "ObjStm"):
                continue
            try:
                data = self.stream_data(num)
                cnt = int(d.get("N", 0))
                first = int(d.get("First", 0))
                hdr = data[:first].decode("latin-1", "replace")
                toks = hdr.split()
                pairs = []
                for i in range(0, min(len(toks), cnt * 2), 2):
                    pairs.append((int(toks[i]), int(toks[i + 1])))
                for i, (onum, off) in enumerate(pairs):
                    end = first + (pairs[i + 1][1] if i + 1 < len(pairs) else len(data))
                    body = data[first + off:end].strip()
                    if onum not in self.raw_objs:
                        additions[onum] = body
            except Exception:
                continue
        for k, v in additions.items():
            self.raw_objs[k] = v

    # ---- public object access ----
    def _resolve(self, v):
        if isinstance(v, PDFRef):
            return self.obj(v[0])
        return v

    def obj(self, num):
        if num in self.dicts:
            return self.dicts[num]
        raw = self.raw_objs.get(num)
        if raw is None:
            return None
        try:
            val = self._parse_value(raw, 0)
        except Exception:
            val = None
        if num in self.streams:
            if not isinstance(val, dict):
                val = {}
            val = PDFStream(self.streams[num], val)
        self.dicts[num] = val
        return val

    def dict(self, num):
        o = self.obj(num)
        if isinstance(o, PDFStream):
            return o.dict
        return o if isinstance(o, dict) else None

    def decoded_stream(self, num):
        o = self.obj(num)
        if isinstance(o, PDFStream):
            raw = o.raw
            d = o.dict
        else:
            raw = self.streams.get(num)
            d = self.dict(num) or {}
            if raw is None:
                return b""
        filters = d.get("Filter")
        if filters is None:
            return raw
        if not isinstance(filters, list):
            filters = [filters]
        data = raw
        for f in filters:
            fn = str(f)
            if fn in ("FlateDecode", "Fl"):
                try:
                    data = zlib.decompress(data)
                except Exception:
                    try:
                        data = zlib.decompress(data, -15)
                    except Exception:
                        try:
                            data = zlib.decompressobj().decompress(data)
                        except Exception:
                            return b""
            elif fn in ("ASCIIHexDecode", "AHx"):
                ch = re.sub(rb"[^0-9A-Fa-f]", b"", data)
                if len(ch) % 2:
                    ch += b"0"
                try:
                    data = bytes.fromhex(ch.decode("ascii"))
                except Exception:
                    return b""
            elif fn in ("ASCII85Decode", "A85"):
                try:
                    import base64
                    data = base64.a85decode(data, adobe=True)
                except Exception:
                    return b""
            else:
                # DCT / JPX / image filter: return raw bytes for caller
                return data
        return data

    def stream_data(self, num):
        return self.decoded_stream(num)

    # ---- pages ----
    def pages(self):
        result = []
        catalog = None
        for num in list(self.raw_objs.keys()):
            d = self.dict(num)
            if isinstance(d, dict) and str(d.get("Type")) == "Catalog":
                catalog = d
                break
        seen = set()

        def get_res(d, inherited):
            r = d.get("Resources", inherited)
            if isinstance(r, PDFRef):
                r = self._resolve(r)
            return r if isinstance(r, dict) else (inherited if isinstance(inherited, dict) else {})

        def walk(num, inherited, depth=0):
            if depth > 64 or num in seen:
                return
            seen.add(num)
            d = self.dict(num)
            if not isinstance(d, dict):
                return
            res = get_res(d, inherited)
            typ = str(d.get("Type"))
            kids = d.get("Kids")
            if isinstance(kids, PDFRef):
                kids = self._resolve(kids)
            if typ == "Page" or not isinstance(kids, list):
                result.append((num, d, res))
                return
            for k in kids:
                if isinstance(k, PDFRef):
                    walk(k[0], res, depth + 1)

        if catalog and isinstance(catalog.get("Pages"), PDFRef):
            walk(catalog["Pages"][0], {}, 0)
        if not result:
            for num in sorted(self.raw_objs.keys()):
                d = self.dict(num)
                if isinstance(d, dict) and str(d.get("Type")) == "Page":
                    res = d.get("Resources")
                    if isinstance(res, PDFRef):
                        res = self._resolve(res)
                    result.append((num, d, res if isinstance(res, dict) else {}))
        return result

    def page_content(self, page_dict):
        c = page_dict.get("Contents")
        if c is None:
            return b""
        parts = []
        def add(x):
            if isinstance(x, PDFRef):
                parts.append(self.decoded_stream(x[0]))
            elif isinstance(x, list):
                for y in x:
                    add(y)
        add(c)
        return b"\n".join(parts)


# ---- PDF font decoding ----

class PDFFont(object):
    def __init__(self, pdf, obj_num):
        self.pdf = pdf
        self.cmap = {}      # bytes -> str
        self.code_lens = [1]
        d = pdf.dict(obj_num) or {}
        self.subtype = str(d.get("Subtype", ""))
        self.basefont = str(d.get("BaseFont", ""))
        tu = d.get("ToUnicode")
        if isinstance(tu, PDFRef):
            try:
                raw = pdf.decoded_stream(tu[0])
                self._parse_cmap(raw)
            except Exception:
                pass
        if not self.cmap:
            # simple encoding fallback
            self.simple = True
        else:
            self.simple = (self.subtype != "Type0" and 2 not in self.code_lens)

    def _parse_cmap(self, data):
        s = data.decode("latin-1", "replace")
        # codespacerange determines possible code lengths
        lens = set()
        for m in re.finditer(r"<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>", s):
            pass
        for blk in re.findall(r"beginbfchar(.*?)endbfchar", s, re.S):
            for m in re.finditer(r"<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>", blk):
                src = bytes.fromhex(m.group(1))
                dst = self._utf16_hex(m.group(2))
                self.cmap[src] = dst
                lens.add(len(src))
        for blk in re.findall(r"beginbfrange(.*?)endbfrange", s, re.S):
            for m in re.finditer(r"<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>\s*(\[[^\]]*\]|<[0-9A-Fa-f]+>)", blk, re.S):
                lo = bytes.fromhex(m.group(1))
                hi = bytes.fromhex(m.group(2))
                ln = len(lo)
                lens.add(ln)
                try:
                    lov = int.from_bytes(lo, "big")
                    hiv = int.from_bytes(hi, "big")
                except Exception:
                    continue
                rhs = m.group(3)
                if rhs.startswith("["):
                    items = re.findall(r"<([0-9A-Fa-f]+)>", rhs)
                    for idx, it in enumerate(items):
                        code = (lov + idx).to_bytes(ln, "big")
                        if code <= hi:
                            self.cmap[code] = self._utf16_hex(it)
                else:
                    base_hex = re.search(r"<([0-9A-Fa-f]+)>", rhs).group(1)
                    base_val = int(base_hex, 16)
                    for v in range(lov, min(hiv, lov + 65535) + 1):
                        code = v.to_bytes(ln, "big")
                        try:
                            self.cmap[code] = self._utf16_int(base_val + (v - lov))
                        except Exception:
                            pass
        self.code_lens = sorted(lens) if lens else [1]

    def _utf16_hex(self, h):
        try:
            b = bytes.fromhex(h)
            return b.decode("utf-16-be", "replace")
        except Exception:
            return ""

    def _utf16_int(self, v):
        if v <= 0xffff:
            b = v.to_bytes(2, "big")
        else:
            b = v.to_bytes(4, "big")
        return b.decode("utf-16-be", "replace")

    def decode(self, b):
        if not b:
            return ""
        if not self.cmap:
            return b.decode("cp1252", "replace")
        out = []
        i = 0
        lens = self.code_lens
        while i < len(b):
            found = False
            for ln in lens:
                if i + ln <= len(b):
                    key = b[i:i + ln]
                    if key in self.cmap:
                        out.append(self.cmap[key])
                        i += ln
                        found = True
                        break
            if not found:
                # try 1 byte fallback
                chunk = b[i:i + 1]
                if chunk in self.cmap:
                    out.append(self.cmap[chunk])
                else:
                    out.append(chunk.decode("cp1252", "replace"))
                i += 1
        return "".join(out)


# ---- content stream tokenizer ----

def tokenize_content(data):
    n = len(data)
    i = 0
    while i < n:
        c = data[i]
        if c in b" \t\r\n\f\x00":
            i += 1
            continue
        if c == 0x25:  # %
            while i < n and data[i] not in (10, 13):
                i += 1
            continue
        if c == 0x28:  # (
            i += 1
            depth = 1
            out = bytearray()
            while i < n and depth > 0:
                b = data[i]
                if b == 0x5c:
                    i += 1
                    if i >= n:
                        break
                    e = data[i]
                    mp = {ord('n'): 10, ord('r'): 13, ord('t'): 9, ord('b'): 8, ord('f'): 12}
                    if e in mp:
                        out.append(mp[e]); i += 1
                    elif e in (40, 41, 92):
                        out.append(e); i += 1
                    elif 48 <= e <= 55:
                        octs = bytes([e]); i += 1
                        for _ in range(2):
                            if i < n and 48 <= data[i] <= 55:
                                octs += bytes([data[i]]); i += 1
                            else:
                                break
                        out.append(int(octs, 8) & 0xff)
                    elif e in (10, 13):
                        i += 1
                        if e == 13 and i < n and data[i] == 10:
                            i += 1
                    else:
                        out.append(e); i += 1
                elif b == 40:
                    depth += 1; out.append(b); i += 1
                elif b == 41:
                    depth -= 1
                    if depth > 0:
                        out.append(b)
                    i += 1
                else:
                    out.append(b); i += 1
            yield ("str", bytes(out))
            continue
        if c == 0x3c:  # <
            if i + 1 < n and data[i + 1] == 0x3c:
                yield ("op", "<<")
                i += 2
                continue
            i += 1
            hx = bytearray()
            while i < n and data[i] != 0x3e:
                ch = data[i]
                if ch in b"0123456789abcdefABCDEF":
                    hx.append(ch)
                i += 1
            i += 1
            if len(hx) % 2:
                hx.append(ord('0'))
            try:
                yield ("str", bytes.fromhex(hx.decode("ascii")))
            except Exception:
                yield ("str", b"")
            continue
        if c == 0x3e and i + 1 < n and data[i + 1] == 0x3e:
            yield ("op", ">>")
            i += 2
            continue
        if c == 0x5b:
            yield ("arr_open", "[")
            i += 1
            continue
        if c == 0x5d:
            yield ("arr_close", "]")
            i += 1
            continue
        if c == 0x2f:  # /name
            i += 1
            st = i
            while i < n and data[i] not in b" \t\r\n\f\x00()<>[]{}/%":
                i += 1
            name = data[st:i].decode("latin-1", "replace")
            name = re.sub(r"#([0-9a-fA-F]{2})", lambda mm: chr(int(mm.group(1), 16)), name)
            yield ("name", PDFName(name))
            continue
        if c in b"+-." or (48 <= c <= 57):
            m = re.match(rb"[+-]?(?:\d+\.?\d*|\.\d+)", data[i:])
            if m:
                tok = m.group(0)
                i += m.end()
                try:
                    val = float(tok) if b"." in tok else int(tok)
                except Exception:
                    val = 0
                yield ("num", val)
                continue
        if c == 0x7b or c == 0x7d:
            yield ("op", chr(c))
            i += 1
            continue
        # operator or keyword
        st = i
        while i < n and data[i] not in b" \t\r\n\f\x00()<>[]{}/%":
            i += 1
        if i == st:
            i += 1
            continue
        word = data[st:i].decode("latin-1", "replace")
        yield ("op", word)


def mat_translate(m, tx, ty):
    # multiply translation into text line matrix
    a, b, c, d, e, f = m
    return (a, b, c, d, e + tx * a + ty * c, f + tx * b + ty * d)


def mat_set_translate(m, tx, ty):
    # Td applies in text space (simple translation with identity scale)
    return (m[0], m[1], m[2], m[3], m[4] + tx * m[0] + ty * m[2], m[5] + tx * m[1] + ty * m[3])


def extract_page_text(pdf, page_dict, resources):
    content = pdf.page_content(page_dict)
    if not content:
        return "", [], []
    out = []
    images = []
    outer_xobjs = resources.get("XObject") if isinstance(resources, dict) else None
    if isinstance(outer_xobjs, PDFRef):
        outer_xobjs = pdf._resolve(outer_xobjs)
    if not isinstance(outer_xobjs, dict):
        outer_xobjs = {}

    tm = (1, 0, 0, 1, 0, 0)
    lm = tm
    last_x = None
    last_y = None
    last_w = 0.0
    have_last = False
    cur_font = None
    font_size = 12.0
    leading = 0.0

    def emit(text):
        nonlocal last_x, last_y, last_w, have_last
        if not text:
            return
        x, y = tm[4], tm[5]
        if have_last:
            dy = abs(y - last_y)
            if dy > max(1.5, font_size * 0.35):
                out.append("\n")
            else:
                gap = x - (last_x + last_w)
                if gap > font_size * 2.4:
                    out.append("\t")
                elif gap > font_size * 0.12:
                    out.append(" ")
        out.append(text)
        last_x = x
        last_y = y
        last_w = max(0.0, len(text) * font_size * 0.52)
        have_last = True

    def show_string(b):
        nonlocal cur_font
        if cur_font is not None:
            s = cur_font.decode(b)
        else:
            s = b.decode("cp1252", "replace")
        s = s.replace("\x00", "")
        emit(s)

    def run_content(buf, res, depth):
        nonlocal tm, lm, cur_font, font_size, leading, have_last, last_x, last_y
        if depth > 8 or not buf:
            return
        fonts = {}
        rfonts = res.get("Font") if isinstance(res, dict) else None
        if isinstance(rfonts, PDFRef):
            rfonts = pdf._resolve(rfonts)
        if isinstance(rfonts, dict):
            for name, ref in rfonts.items():
                if isinstance(ref, PDFRef):
                    try:
                        fonts[str(name)] = PDFFont(pdf, ref[0])
                    except Exception:
                        pass
        xobjs = res.get("XObject") if isinstance(res, dict) else None
        if isinstance(xobjs, PDFRef):
            xobjs = pdf._resolve(xobjs)
        if not isinstance(xobjs, dict):
            xobjs = {}

        operands = []
        arr_stack = []
        # local text state restored around forms
        saved_state = (tm, lm, have_last, last_x, last_y)
        for kind, val in tokenize_content(buf):
            if kind in ("str", "num", "name"):
                if arr_stack:
                    arr_stack[-1].append(val)
                else:
                    operands.append((kind, val))
                continue
            if kind == "arr_open":
                arr_stack.append([])
                continue
            if kind == "arr_close":
                if arr_stack:
                    arr = arr_stack.pop()
                    if arr_stack:
                        arr_stack[-1].append(arr)
                    else:
                        operands.append(("arr", arr))
                continue
            if kind != "op":
                continue
            op = val
            if op == "BI":
                continue
            try:
                if op == "BT":
                    tm = (1, 0, 0, 1, 0, 0)
                    lm = tm
                elif op == "ET":
                    pass
                elif op == "Tf" and len(operands) >= 2:
                    fname = str(operands[-2][1])
                    cur_font = fonts.get(fname)
                    try:
                        font_size = float(operands[-1][1])
                    except Exception:
                        font_size = 12.0
                elif op == "TL" and operands:
                    try:
                        leading = float(operands[-1][1])
                    except Exception:
                        pass
                elif op == "Tm" and len(operands) >= 6:
                    vals = [float(x[1]) for x in operands[-6:]]
                    tm = tuple(vals)
                    lm = tm
                elif op in ("Td", "TD") and len(operands) >= 2:
                    tx = float(operands[-2][1]); ty = float(operands[-1][1])
                    if op == "TD":
                        leading = -ty
                    lm = mat_set_translate(lm, tx, ty)
                    tm = lm
                elif op == "T*":
                    lm = mat_set_translate(lm, 0, -leading)
                    tm = lm
                elif op in ("Tj", "'", '"'):
                    if op in ("'", '"'):
                        lm = mat_set_translate(lm, 0, -leading)
                        tm = lm
                    if operands:
                        k, v = operands[-1]
                        if k == "str":
                            show_string(v)
                elif op == "TJ":
                    if operands:
                        k, v = operands[-1]
                        if k == "arr":
                            parts = []
                            for el in v:
                                if isinstance(el, bytes):
                                    parts.append(el)
                                elif isinstance(el, (int, float)) and el < -160:
                                    parts.append(b" ")
                            if parts:
                                # join raw bytes; font may be multibyte, but each
                                # element boundaries are safe for simple encodings
                                allb = b"".join(parts)
                                show_string(allb)
                elif op == "Do" and operands:
                    nm = str(operands[-1][1])
                    images.append(nm)
                    ref = xobjs.get(nm)
                    if isinstance(ref, PDFRef) and depth < 8:
                        o = pdf.obj(ref[0])
                        if isinstance(o, PDFStream) and str(o.dict.get("Subtype")) == "Form":
                            fd = o.dict
                            fres = fd.get("Resources")
                            if isinstance(fres, PDFRef):
                                fres = pdf._resolve(fres)
                            # reset local text position around nested form
                            out.append("\n")
                            tm = (1, 0, 0, 1, 0, 0)
                            lm = tm
                            have_last = False
                            fdata = pdf.decoded_stream(ref[0])
                            run_content(fdata, fres if isinstance(fres, dict) else {}, depth + 1)
                            out.append("\n")
                            tm, lm, have_last, last_x, last_y = (1, 0, 0, 1, 0, 0), (1, 0, 0, 1, 0, 0), False, None, None
            except Exception:
                pass
            operands = []
        if depth == 0:
            pass
        else:
            # leave form state clean for outer content
            pass

    run_content(content, resources if isinstance(resources, dict) else {}, 0)
    txt = "".join(out)
    txt = norm_newlines(txt)
    lines = []
    for ln in txt.split("\n"):
        cols = [re.sub(r"[ ]+", " ", c).strip(" ") for c in ln.split("\t")]
        ln2 = "\t".join(cols).strip("\t")
        if ln2.strip():
            lines.append(ln2.rstrip())
    txt = "\n".join(lines)
    return txt, images, outer_xobjs


# ---- OCR of PDF page images ----

def find_tess(tess_exe, tessdata, langs):
    if not tess_exe or not os.path.isfile(tess_exe):
        tess_exe, td = fallback_find_tesseract()
        if not tessdata:
            tessdata = td
    if not tess_exe:
        return None
    if not langs:
        langs = "eng"
    return (tess_exe, tessdata or "", langs)


def tsv_to_text(tsv_path):
    rows = []
    try:
        with open(tsv_path, "r", encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
    except Exception:
        return ""
    if not lines:
        return ""
    header = lines[0].split("\t")
    try:
        idx = {k: header.index(k) for k in ("left", "top", "width", "height", "conf", "text")}
    except Exception:
        return ""
    words = []
    for ln in lines[1:]:
        parts = ln.split("\t")
        if len(parts) <= max(idx.values()):
            continue
        try:
            conf = float(parts[idx["conf"]])
        except Exception:
            continue
        txt = parts[idx["text"]].strip()
        if not txt:
            continue
        left = int(float(parts[idx["left"]]))
        top = int(float(parts[idx["top"]]))
        width = int(float(parts[idx["width"]]))
        height = int(float(parts[idx["height"]]))
        words.append((top, left, width, height, conf, txt))
    if not words:
        return ""
    # group into visual lines by vertical overlap
    words.sort(key=lambda w: (w[0] + w[3] / 2.0, w[1]))
    vlines = []
    for w in words:
        cy = w[0] + w[3] / 2.0
        placed = False
        for vl in vlines:
            lh = max(8, min(vl["h"], w[3]))
            if abs(cy - vl["cy"]) <= max(6, lh * 0.55):
                vl["words"].append(w)
                vl["cy"] = sum(x[0] + x[3] / 2.0 for x in vl["words"]) / len(vl["words"])
                vl["h"] = max(vl["h"], w[3])
                placed = True
                break
        if not placed:
            vlines.append({"cy": cy, "h": w[3], "words": [w]})
    vlines.sort(key=lambda l: l["cy"])
    # build segments per line, splitting on large horizontal gaps
    all_segments = []
    for vl in vlines:
        ws = sorted(vl["words"], key=lambda w: w[1])
        lh = max(8, int(sum(w[3] for w in ws) / len(ws)))
        segs = []
        cur = []
        cur_right = None
        for w in ws:
            if cur:
                gap = w[1] - cur_right
                if gap > max(lh * 1.8, 40):
                    segs.append(cur)
                    cur = []
                    cur_right = None
            cur.append(w)
            cur_right = max(cur_right or 0, w[1] + w[2])
        if cur:
            segs.append(cur)
        seg_objs = []
        for seg in segs:
            text = ""
            prev = None
            for w in seg:
                t = w[5]
                if prev is not None:
                    if re.match(r"^[.,;:!?\)\]\}%]+$", t):
                        pass
                    elif re.match(r"^[\(\[\{\"'`]+$", prev[5]):
                        pass
                    else:
                        text += " "
                text += t
                prev = w
            seg_objs.append({"left": seg[0][1], "right": max(w[1] + w[2] for w in seg), "text": text})
        all_segments.extend(seg_objs)
        vl["segments"] = seg_objs
    # cluster segment left positions into columns; prefer segments that
    # actually share a line with another column (centered headings otherwise
    # bridge the gap)
    if all_segments:
        multi_lefts = []
        for vl in vlines:
            if len(vl.get("segments", [])) >= 2:
                for s in vl["segments"]:
                    multi_lefts.append(s["left"])
        max_right = max(s["right"] for s in all_segments)
        lefts = sorted(set(multi_lefts if multi_lefts else [s["left"] for s in all_segments]))
        best_i = -1
        best_gap = 0
        for i in range(1, len(lefts)):
            g = lefts[i] - lefts[i - 1]
            if g > best_gap:
                best_gap = g
                best_i = i
        split_thr = max(60, max_right * 0.12)
        if best_i > 0 and best_gap >= split_thr:
            a = lefts[:best_i]
            b = lefts[best_i:]
            centers = [sum(a) / len(a), sum(b) / len(b)]
        else:
            centers = [sum(lefts) / len(lefts)] if lefts else [0]
    else:
        centers = [0]
    def col_index(left):
        best = 0; bd = 1e18
        for i, c in enumerate(centers):
            dd = abs(left - c)
            if dd < bd:
                bd = dd; best = i
        return best
    # rebuild lines with tab slots; insert blank line between widely separated blocks?
    out_lines = []
    last_line_cy = None
    for vl in vlines:
        cols = {}
        for s in vl.get("segments", []):
            ci = col_index(s["left"])
            if ci in cols:
                cols[ci] += " " + s["text"]
            else:
                cols[ci] = s["text"]
        maxc = max(cols.keys()) if cols else -1
        parts = [cols.get(i, "") for i in range(maxc + 1)]
        line = "\t".join(parts).rstrip()
        if line.strip():
            # blank line if vertical gap large (new block/section)
            if last_line_cy is not None:
                lh = max(10, vl["h"])
                if vl["cy"] - last_line_cy > lh * 2.6:
                    out_lines.append("")
            out_lines.append(line)
            last_line_cy = vl["cy"]
    return "\n".join(out_lines)


def ocr_file_with_tess(path, ext, tinfo):
    if not tinfo:
        return ""
    tess_exe, tessdata, langs = tinfo
    tmpdir = tempfile.mkdtemp(prefix="romsetbor_doc_ocr_")
    try:
        base = os.path.join(tmpdir, "page")
        cmd = [tess_exe, path, base, "-l", langs, "--psm", "3", "tsv"]
        if tessdata:
            cmd[3:3] = ["--tessdata-dir", tessdata]
        try:
            subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           timeout=45, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        except Exception as e:
            sys.stderr.write("pdf OCR failed: %s\n" % e)
            return ""
        tsv = base + ".tsv"
        if os.path.isfile(tsv):
            return tsv_to_text(tsv)
        txt = base + ".txt"
        if os.path.isfile(txt):
            return decode_bytes(open(txt, "rb").read())
        return ""
    finally:
        shutil.rmtree(tmpdir, ignore_errors=True)


def write_bmp(path, width, height, pixels, channels):
    # pixels: bytes for grayscale or RGB; channels 1 or 3
    row_raw = width * channels
    row_pad = (4 - (row_raw % 4)) % 4
    row_size = row_raw + row_pad
    pixel_size = row_size * height
    off = 54
    header = bytearray()
    header += b"BM"
    header += (off + pixel_size).to_bytes(4, "little")
    header += (0).to_bytes(4, "little")
    header += off.to_bytes(4, "little")
    header += (40).to_bytes(4, "little")
    header += width.to_bytes(4, "little", signed=True)
    header += height.to_bytes(4, "little", signed=True)
    header += (1).to_bytes(2, "little")
    header += (24 if channels == 3 else 8).to_bytes(2, "little")
    header += (0).to_bytes(4, "little")
    header += pixel_size.to_bytes(4, "little")
    header += (2835).to_bytes(4, "little")
    header += (2835).to_bytes(4, "little")
    header += (0).to_bytes(4, "little")
    header += (0).to_bytes(4, "little")
    out = bytearray(header)
    for y in range(height - 1, -1, -1):
        row = pixels[y * row_raw:(y + 1) * row_raw]
        if channels == 1:
            if len(row) != width:
                row = bytes(width)
            out += row
        else:
            if len(row) != width * 3:
                out += bytes(width * 3)
            else:
                for i in range(0, len(row), 3):
                    out += bytes((row[i + 2], row[i + 1], row[i]))
        out += bytes(row_pad)
    with open(path, "wb") as f:
        f.write(out)


def pdf_image_to_ocr_bytes(pdf, num):
    o = pdf.obj(num)
    if not isinstance(o, PDFStream):
        return None
    d = o.dict
    try:
        w = int(d.get("Width", 0))
        h = int(d.get("Height", 0))
    except Exception:
        return None
    if w <= 0 or h <= 0:
        return None
    filters = d.get("Filter")
    if not isinstance(filters, list):
        filters = [filters] if filters is not None else []
    fnames = [str(x) for x in filters]
    if any(x in ("DCTDecode", "DCT") for x in fnames):
        return ("jpg", o.raw)
    if any(x in ("JPXDecode",) for x in fnames):
        return None
    try:
        raw = pdf.decoded_stream(num)
    except Exception:
        return None
    if not raw:
        return None
    cs = d.get("ColorSpace")
    if isinstance(cs, PDFRef):
        cs = pdf._resolve(cs)
    bpc = int(d.get("BitsPerComponent", 8) or 8)
    # indexed palette
    palette = None
    base_cs = cs
    if isinstance(cs, list) and cs:
        if str(cs[0]) == "Indexed" and len(cs) >= 4:
            base_cs = cs[1]
            # lookup string may be ref/bytes
            lookup = cs[3]
            if isinstance(lookup, PDFRef):
                lookup = pdf._resolve(lookup)
            if isinstance(lookup, bytes):
                palette = lookup
    if isinstance(base_cs, list) and base_cs:
        csname = str(base_cs[0])
    else:
        csname = str(base_cs) if base_cs is not None else "DeviceGray"
    if bpc != 8:
        # expand 1-bit / 4-bit grayscale simple
        if bpc in (1, 4) and raw:
            out = bytearray()
            per_byte = 8 // bpc
            mask = (1 << bpc) - 1
            scale = 255 // mask
            for b in raw:
                for k in range(per_byte):
                    v = (b >> (8 - bpc * (k + 1))) & mask
                    out.append(v * scale)
            raw = bytes(out)
            bpc = 8
        else:
            return None
    if "Gray" in csname:
        ch = 1
    elif "RGB" in csname:
        ch = 3
    elif "CMYK" in csname:
        ch = 4
    else:
        ch = 1
    if palette is not None:
        # indexed raw indices -> RGB / Gray palette
        out = bytearray()
        pal_gray = ("Gray" in str(base_cs)) or ("DeviceGray" in str(base_cs))
        for i in range(min(len(raw), w * h)):
            idx = raw[i]
            if pal_gray:
                out.append(palette[idx] if idx < len(palette) else 0)
            else:
                p = idx * 3
                if p + 2 < len(palette):
                    g = int(0.299 * palette[p] + 0.587 * palette[p + 1] + 0.114 * palette[p + 2])
                    out.append(g)
                else:
                    out.append(0)
        return ("bmp", (w, h, 1, bytes(out)))
    if ch == 4 and len(raw) >= w * h * 4:
        out = bytearray(w * h)
        for i in range(w * h):
            c, m, y, k = raw[i * 4:i * 4 + 4]
            r = 255 - min(255, c + k)
            g = 255 - min(255, m + k)
            b = 255 - min(255, y + k)
            out[i] = int((r * 299 + g * 587 + b * 114) / 1000)
        return ("bmp", (w, h, 1, bytes(out)))
    if ch == 3:
        if len(raw) < w * h * 3:
            return None
        # convert to grayscale for OCR
        rgb = raw[:w * h * 3]
        gray = bytearray(w * h)
        for i in range(w * h):
            r, g, b = rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]
            gray[i] = int((r * 299 + g * 587 + b * 114) / 1000)
        return ("bmp", (w, h, 1, bytes(gray)))
    if len(raw) < w * h:
        return None
    return ("bmp", (w, h, 1, raw[:w * h]))


def pdf_page_ocr_text(pdf, page_num, images_on_page, xobjs, tinfo):
    if not tinfo or not images_on_page or not isinstance(xobjs, dict):
        return ""
    found = []
    seen = set()
    for nm in images_on_page:
        ref = xobjs.get(nm)
        if not isinstance(ref, PDFRef):
            continue
        onum = ref[0]
        if onum in seen:
            continue
        seen.add(onum)
        o = pdf.obj(onum)
        if not isinstance(o, PDFStream):
            continue
        try:
            w = int(o.dict.get("Width", 0)); h = int(o.dict.get("Height", 0))
        except Exception:
            continue
        area = w * h
        if w < 120 or h < 80 or area < 60000:
            continue
        found.append((area, onum))
    if not found:
        return ""
    found.sort(reverse=True)
    found = found[:4]
    texts = []
    tmpdir = tempfile.mkdtemp(prefix="romsetbor_doc_img_")
    try:
        for area, onum in found:
            try:
                res = pdf_image_to_ocr_bytes(pdf, onum)
            except Exception:
                res = None
            if not res:
                continue
            kind, payload = res
            path = os.path.join(tmpdir, "img_%d.%s" % (onum, kind))
            if kind == "jpg":
                with open(path, "wb") as f:
                    f.write(payload)
            else:
                w, h, ch, pixels = payload
                write_bmp(path, w, h, pixels, ch)
            t = ocr_file_with_tess(path, kind, tinfo)
            if t:
                texts.append(t)
    finally:
        shutil.rmtree(tmpdir, ignore_errors=True)
    return "\n".join(texts)


def pdf_to_text(path, tess_exe="", tessdata="", langs="eng"):
    try:
        data = open(path, "rb").read()
    except Exception as e:
        sys.stderr.write("pdf read failed: %s\n" % e)
        return ""
    try:
        pdf = PDFParser(data)
    except Exception as e:
        sys.stderr.write("pdf parse failed: %s\n" % e)
        return ""
    tinfo = find_tess(tess_exe, tessdata, langs)
    pages = pdf.pages()
    if not pages:
        sys.stderr.write("pdf has no pages\n")
        return ""
    out = []
    ocr_needed = 0
    ocr_done = 0
    for idx, (num, pdict, res) in enumerate(pages):
        try:
            txt, images, xobjs = extract_page_text(pdf, pdict, res if isinstance(res, dict) else {})
        except Exception as e:
            txt, images, xobjs = "", [], {}
        if len(re.sub(r"[^A-Za-z0-9]", "", txt)) >= 20:
            if txt.strip():
                out.append(txt)
            continue
        # scanned / image page (or sparse text)
        if txt.strip():
            out.append(txt)
        if images:
            ocr_needed += 1
            oc = pdf_page_ocr_text(pdf, idx, images, xobjs, tinfo)
            if oc.strip():
                ocr_done += 1
                out.append(oc)
    text = norm_newlines("\n".join(out))
    # tidy blank lines
    lines = []
    blank = 0
    for ln in text.split("\n"):
        if ln.strip():
            lines.append(ln.rstrip())
            blank = 0
        else:
            blank += 1
            if blank <= 1:
                lines.append("")
    text = "\n".join(lines).strip()
    if not text and ocr_needed and not tinfo:
        sys.stderr.write("pdf appears scanned and OCR helper/tesseract is unavailable\n")
    return text + ("\n" if text else "")


# ---------------------------------------------------------------------------
# plain / extensionless
# ---------------------------------------------------------------------------

def plain_to_text(path):
    raw = open(path, "rb").read()
    if raw.startswith(b"\xff\xfe") or raw.startswith(b"\xfe\xff"):
        return norm_newlines(decode_bytes(raw, ("utf-16", "utf-8", "cp1252", "latin-1")))
    # sniff binary
    sample = raw[:4096]
    if b"\x00" in sample:
        return ""
    txt = decode_bytes(raw)
    txt = norm_newlines(txt)
    printable = sum(1 for c in txt[:4096] if c.isprintable() or c in "\n\r\t")
    if txt and printable < len(txt[:4096]) * 0.75:
        return ""
    return txt


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main():
    if len(sys.argv) < 2:
        sys.stderr.write("usage: gameinfo_doc_helper.py <file> [tesseract] [tessdata] [langs]\n")
        return 2
    path = sys.argv[1]
    tess_exe = sys.argv[2] if len(sys.argv) > 2 else ""
    tessdata = sys.argv[3] if len(sys.argv) > 3 else ""
    langs = sys.argv[4] if len(sys.argv) > 4 else "eng"
    if not os.path.isfile(path):
        sys.stderr.write("file not found\n")
        return 1
    ext = os.path.splitext(path)[1].lower()
    try:
        if ext in (".html", ".htm"):
            txt = html_to_text(open(path, "rb").read())
        elif ext == ".rtf":
            txt = rtf_to_text(open(path, "rb").read())
        elif ext == ".docx":
            txt = docx_to_text(path)
        elif ext == ".pdf":
            txt = pdf_to_text(path, tess_exe, tessdata, langs)
        else:
            txt = plain_to_text(path)
    except Exception as e:
        sys.stderr.write("conversion failed: %s\n" % e)
        return 1
    sys.stdout.buffer.write(txt.encode("utf-8", "replace"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
