/*
 * RomsetBOR - game info extractor (--extract-info / --extract-info-all).
 *
 * Reads a .pak / unpacked folder without launching an engine:
 *  - playable characters and `com` moves from data/models.txt + model files
 *  - text documents and images from _Data\<Game> (or --data-dir)
 *  - OCR of images with Tesseract (all GIF frames; preprocessing + threshold)
 *  - matches documented move names to pak moves by character + normalised
 *    input sequence, writing <cache_key>.info.json schema v1.
 * Never writes user.json or anything inside game folders.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#define g_stat _stat64
typedef struct _stat64 g_stat_t;
#define g_getpid _getpid
#else
#include <unistd.h>
#define g_stat stat
typedef struct stat g_stat_t;
#define g_getpid getpid
#endif
#include <dirent.h>

#include "gameinfo.h"
#include "move_input.h"
#include "gameinfo_extract.h"
#include "gameinfo_ocr.h"
#include "../common/ob_json.h"
#include "gameinfo_reviewed.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* ======================================================================== */
/* Small utilities                                                          */
/* ======================================================================== */

static void *g_xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n);
    if (!q && n)
        abort();
    return q;
}

static char *g_strdup(const char *s)
{
    size_t n;
    char *d;
    if (!s) s = "";
    n = strlen(s) + 1;
    d = (char *)malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static void g_trim_inplace(char *s)
{
    char *p = s, *e;
    size_t n;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    e = s + n;
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
}

static int g_ci_equal(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int g_ends_with_ci(const char *s, const char *suffix)
{
    size_t n = s ? strlen(s) : 0, m = suffix ? strlen(suffix) : 0, i;
    if (m > n) return 0;
    s += n - m;
    for (i = 0; i < m; i++)
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)suffix[i]))
            return 0;
    return 1;
}

static const char *g_basename(const char *p)
{
    const char *b = p ? p : "", *q;
    for (q = b; *q; q++)
        if (*q == '/' || *q == '\\') b = q + 1;
    return b;
}

static void g_dirname(const char *p, char *out, size_t cap)
{
    const char *b = g_basename(p);
    size_t n = (size_t)(b - p);
    while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\')) n--;
    if (n >= cap) n = cap - 1;
    if (n == 0)
    {
        snprintf(out, cap, ".");
        return;
    }
    memcpy(out, p, n);
    out[n] = 0;
}

static void g_stem(const char *p, char *out, size_t cap)
{
    const char *b = g_basename(p);
    const char *dot = strrchr(b, '.');
    size_t n = dot && dot != b ? (size_t)(dot - b) : strlen(b);
    if (n >= cap) n = cap - 1;
    memcpy(out, b, n);
    out[n] = 0;
}

static void g_slash(char *s)
{
    for (; s && *s; s++)
        if (*s == '\\') *s = '/';
}

static void g_lower_slash(char *s)
{
    for (; s && *s; s++)
    {
        unsigned char c = (unsigned char)*s;
        if (c == '\\') *s = '/';
        else if (c >= 'A' && c <= 'Z') *s = (char)(c - 'A' + 'a');
    }
}

static void g_join(char *out, size_t cap, const char *a, const char *b)
{
    size_t al = a ? strlen(a) : 0;
    while (al > 1 && (a[al - 1] == '/' || a[al - 1] == '\\')) al--;
    if (al == 0)
        snprintf(out, cap, "%s", b ? b : "");
    else if (b && b[0])
        snprintf(out, cap, "%.*s/%s", (int)al, a, b);
    else
        snprintf(out, cap, "%.*s", (int)al, a);
}

static int g_is_dir(const char *path)
{
    g_stat_t st;
    return path && path[0] && g_stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int g_is_file(const char *path)
{
    g_stat_t st;
    return path && path[0] && g_stat(path, &st) == 0 && (st.st_mode & S_IFMT) != S_IFDIR;
}

static int g_mkdir_p(const char *path)
{
    char tmp[2048];
    size_t n, i;
    if (!path || !path[0]) return 0;
    snprintf(tmp, sizeof(tmp), "%s", path);
    g_slash(tmp);
    n = strlen(tmp);
    for (i = 1; i < n; i++)
    {
        if (tmp[i] == '/')
        {
            char save = tmp[i];
            tmp[i] = 0;
            if (tmp[0] && !(strlen(tmp) == 2 && tmp[1] == ':'))
            {
#ifdef _WIN32
                _mkdir(tmp);
#else
                mkdir(tmp, 0777);
#endif
            }
            tmp[i] = save;
        }
    }
#ifdef _WIN32
    _mkdir(tmp);
#else
    mkdir(tmp, 0777);
#endif
    return g_is_dir(path);
}

static void g_fullpath(const char *path, char *out, size_t cap)
{
#ifdef _WIN32
    if (_fullpath(out, path, cap))
        return;
#endif
    snprintf(out, cap, "%s", path);
}

#ifdef _WIN32
static void g_utf8_from_wide(const wchar_t *w, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!w) return;
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL) <= 0)
        out[0] = 0;
}

static int g_short_path_wide(const wchar_t *w, char *out, size_t cap)
{
    wchar_t sp[2048];
    DWORD n;
    if (!out || cap == 0) return 0;
    out[0] = 0;
    n = GetShortPathNameW(w, sp, (DWORD)(sizeof(sp) / sizeof(sp[0])));
    if (n == 0 || n >= sizeof(sp) / sizeof(sp[0]))
        return 0;
    if (WideCharToMultiByte(CP_ACP, 0, sp, -1, out, (int)cap, NULL, NULL) <= 0)
        return 0;
    return 1;
}

static void g_long_utf8_path(const char *ansi_path, char *out, size_t cap)
{
    wchar_t w[2048], lw[2048];
    if (!out || cap == 0) return;
    out[0] = 0;
    if (MultiByteToWideChar(CP_ACP, 0, ansi_path, -1, w, 2048) <= 0)
    {
        snprintf(out, cap, "%s", ansi_path ? ansi_path : "");
        return;
    }
    if (GetLongPathNameW(w, lw, 2048) > 0)
        g_utf8_from_wide(lw, out, cap);
    else
        g_utf8_from_wide(w, out, cap);
    if (!out[0])
        snprintf(out, cap, "%s", ansi_path ? ansi_path : "");
}

static int g_wide_to_ansi(const wchar_t *w, char *out, size_t cap)
{
    if (!out || cap == 0) return 0;
    out[0] = 0;
    return WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)cap, NULL, NULL) > 0;
}
#endif

static char *g_read_file(const char *path, size_t *len_out)
{
    FILE *f;
    long size;
    char *buf;
    if (len_out) *len_out = 0;
    f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0)
    {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)size + 1);
    if (!buf) { fclose(f); return NULL; }
    if (size > 0 && fread(buf, 1, (size_t)size, f) != (size_t)size)
    {
        free(buf); fclose(f); return NULL;
    }
    buf[size] = 0;
    fclose(f);
    if (len_out) *len_out = (size_t)size;
    return buf;
}

/* ======================================================================== */
/* SHA-256                                                                  */
/* ======================================================================== */

typedef struct
{
    uint32_t h[8];
    uint64_t total;
    unsigned char buf[64];
    size_t buflen;
} sha256_ctx;

static uint32_t sha_rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha_transform(sha256_ctx *c, const unsigned char *p)
{
    static const uint32_t k[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t w[64], a, b, cc, d, e, f, g, h;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
               ((uint32_t)p[i * 4 + 2] << 8) | p[i * 4 + 3];
    for (; i < 64; i++)
    {
        uint32_t s0 = sha_rotr(w[i - 15], 7) ^ sha_rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = sha_rotr(w[i - 2], 17) ^ sha_rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
    e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
    for (i = 0; i < 64; i++)
    {
        uint32_t s1 = sha_rotr(e, 6) ^ sha_rotr(e, 11) ^ sha_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + s1 + ch + k[i] + w[i];
        uint32_t s0 = sha_rotr(a, 2) ^ sha_rotr(a, 13) ^ sha_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha_init(sha256_ctx *c)
{
    c->h[0] = 0x6a09e667u; c->h[1] = 0xbb67ae85u; c->h[2] = 0x3c6ef372u; c->h[3] = 0xa54ff53au;
    c->h[4] = 0x510e527fu; c->h[5] = 0x9b05688cu; c->h[6] = 0x1f83d9abu; c->h[7] = 0x5be0cd19u;
    c->total = 0; c->buflen = 0;
}

static void sha_update(sha256_ctx *c, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    c->total += len;
    while (len > 0)
    {
        size_t n = 64 - c->buflen;
        if (n > len) n = len;
        memcpy(c->buf + c->buflen, p, n);
        c->buflen += n; p += n; len -= n;
        if (c->buflen == 64)
        {
            sha_transform(c, c->buf);
            c->buflen = 0;
        }
    }
}

static void sha_final(sha256_ctx *c, char out[65])
{
    uint64_t bits = c->total * 8;
    unsigned char pad = 0x80;
    unsigned char zero = 0;
    unsigned char lenb[8];
    int i;
    sha_update(c, &pad, 1);
    while (c->buflen != 56)
        sha_update(c, &zero, 1);
    for (i = 0; i < 8; i++)
        lenb[i] = (unsigned char)(bits >> (56 - i * 8));
    sha_update(c, lenb, 8);
    for (i = 0; i < 8; i++)
        snprintf(out + i * 8, 9, "%08x", c->h[i]);
    out[64] = 0;
}

static int g_file_sha256(const char *path, char out[65])
{
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    sha256_ctx c;
    size_t n;
    if (!f) return 0;
    buf = (unsigned char *)malloc(1024 * 1024);
    if (!buf) { fclose(f); return 0; }
    sha_init(&c);
    while ((n = fread(buf, 1, 1024 * 1024, f)) > 0)
        sha_update(&c, buf, n);
    fclose(f);
    free(buf);
    sha_final(&c, out);
    return 1;
}

/* ======================================================================== */
/* Text decoding, language detection                                       */
/* ======================================================================== */

static const uint16_t cp1252_tab[128] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF
};
static const uint16_t cp1253_tab[128] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x0088, 0x2030, 0x008A, 0x2039, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x009A, 0x203A, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0385, 0x0386, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x2015,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x00B5, 0x00B6, 0x00B7, 0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
    0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397, 0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
    0x03A0, 0x03A1, 0x00D2, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7, 0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
    0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7, 0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
    0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7, 0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0x00FF
};
static const uint16_t cp1251_tab[128] = {
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F
};

static int utf8_valid(const unsigned char *s, size_t n)
{
    size_t i = 0;
    while (i < n)
    {
        unsigned char c = s[i];
        int extra;
        unsigned int cp;
        if (c < 0x80) { i++; continue; }
        if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
        else return 0;
        if (i + (size_t)extra >= n) return 0;
        if (extra == 1 && cp < 2) return 0;
        if (extra == 2 && cp == 0) return 0;
        if (extra == 3 && (cp == 0 || cp > 4)) return 0;
        {
            int k;
            for (k = 1; k <= extra; k++)
            {
                if ((s[i + (size_t)k] & 0xC0) != 0x80) return 0;
                cp = (cp << 6) | (s[i + (size_t)k] & 0x3F);
            }
        }
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
        i += (size_t)extra + 1;
    }
    return 1;
}

static size_t utf8_put(char *out, size_t cap, size_t used, unsigned int cp)
{
    if (cp <= 0x7F)
    {
        if (used + 1 < cap) out[used++] = (char)cp;
    }
    else if (cp <= 0x7FF)
    {
        if (used + 2 < cap)
        {
            out[used++] = (char)(0xC0 | (cp >> 6));
            out[used++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    else if (cp <= 0xFFFF)
    {
        if (used + 3 < cap)
        {
            out[used++] = (char)(0xE0 | (cp >> 12));
            out[used++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[used++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    else
    {
        if (used + 4 < cap)
        {
            out[used++] = (char)(0xF0 | (cp >> 18));
            out[used++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[used++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[used++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    return used;
}

static char *g_decode_utf16(const unsigned char *raw, size_t len, int le)
{
    char *out = (char *)malloc(len * 3 + 4);
    size_t used = 0, i = 2;
    if (!out) return NULL;
    while (i + 1 < len)
    {
        unsigned int u = le ? (unsigned int)(raw[i] | (raw[i + 1] << 8)) :
                             (unsigned int)((raw[i] << 8) | raw[i + 1]);
        i += 2;
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < len)
        {
            unsigned int u2 = le ? (unsigned int)(raw[i] | (raw[i + 1] << 8)) :
                                  (unsigned int)((raw[i] << 8) | raw[i + 1]);
            if (u2 >= 0xDC00 && u2 <= 0xDFFF)
            {
                unsigned int cp = 0x10000u + ((u - 0xD800u) << 10) + (u2 - 0xDC00u);
                i += 2;
                used = utf8_put(out, len * 3 + 3, used, cp);
                continue;
            }
        }
        if (u == 0)
            continue;
        used = utf8_put(out, len * 3 + 3, used, u);
    }
    out[used] = 0;
    return out;
}

static char *g_decode_cp(const unsigned char *raw, size_t len, const uint16_t *tab)
{
    char *out = (char *)malloc(len * 3 + 4);
    size_t used = 0, i;
    if (!out) return NULL;
    for (i = 0; i < len; i++)
    {
        unsigned int c = raw[i];
        if (c == 0)
            continue;
        if (c >= 0x80)
            c = tab[c - 0x80];
        used = utf8_put(out, len * 3 + 3, used, c);
    }
    out[used] = 0;
    return out;
}

static int g_word_count_ascii(const char *text, const char *const *words, int nwords)
{
    int hits = 0, i;
    const char *p = text;
    while (*p)
    {
        char w[40];
        size_t n = 0;
        while (*p && !isalpha((unsigned char)*p)) p++;
        while (*p && isalpha((unsigned char)*p))
        {
            if (n + 1 < sizeof(w)) w[n++] = (char)tolower((unsigned char)*p);
            p++;
        }
        w[n] = 0;
        if (!n) continue;
        for (i = 0; i < nwords; i++)
            if (!strcmp(w, words[i])) { hits++; break; }
    }
    return hits;
}

static int g_count_utf8_substr(const char *text, const char *needle)
{
    int n = 0;
    size_t nl = strlen(needle);
    const char *p = text;
    if (!nl) return 0;
    while ((p = strstr(p, needle)) != NULL)
    {
        n++;
        p += nl;
    }
    return n;
}

static int g_utf8_category_score(const char *text, int cat)
{
    const unsigned char *p = (const unsigned char *)text;
    int chars = 0;
    while (*p)
    {
        unsigned int cp;
        if (*p < 0x80) { cp = *p++; }
        else if ((*p & 0xE0) == 0xC0 && p[1]) { cp = ((*p & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((*p & 0xF0) == 0xE0 && p[1] && p[2])
        {
            cp = ((*p & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            p += 3;
        }
        else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3])
        {
            cp = ((*p & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
            p += 4;
        }
        else { p++; continue; }
        if (cat == 1 && cp >= 0x0370 && cp <= 0x03FF) chars++;
        else if (cat == 2 && cp >= 0x0400 && cp <= 0x04FF) chars++;
        else if (cat == 3 && cp >= 0x3040 && cp <= 0x30FF) chars++;
    }
    return chars;
}

static int g_score_encoding_candidate(const char *text, int cat)
{
    static const char *const latin_words[] = {
        "the","and","you","for","with","this","that","from","game","move","press",
        "el","la","los","las","de","que","en","un","una","por","para","con","del","juego",
        "il","che","per","non","una","sono","gioco","del","della",
        "le","les","des","est","dans","pour","avec","pas","jeu","une",
        "der","die","das","und","ist","nicht","mit","fur","den","dem","spiel"
    };
    static const char *const greek_words_utf8[] = {
        "\xCE\xBA\xCE\xB1\xCE\xB9", /* και */
        "\xCF\x84\xCE\xBF",         /* το */
        "\xCF\x84\xCE\xB1",         /* τα */
        "\xCF\x84\xCE\xB7\xCF\x82", /* της */
        "\xCF\x84\xCF\x89\xCE\xBD", /* των */
        "\xCE\xBD\xCE\xB1",         /* να */
        "\xCE\xBC\xCE\xB5",         /* με */
        "\xCE\xB3\xCE\xB9\xCE\xB1", /* για */
        "\xCF\x80\xCE\xBF\xCF\x85", /* που */
        "\xCE\xB4\xCE\xB5\xCE\xBD", /* δεν */
        "\xCE\xB5\xCE\xAF\xCE\xBD\xCE\xB1\xCE\xB9", /* είναι */
        "\xCE\xB1\xCF\x80\xCF\x8C", /* από */
        "\xCF\x83\xCF\x84\xCE\xBF", /* στο */
        "\xCF\x83\xCF\x84\xCE\xB7", /* στη */
        "\xCE\xB5\xCE\xBD\xCE\xB1", /* ενα */
        "\xCE\xBC\xCE\xB9\xCE\xB1"  /* μια */
    };
    static const char *const russian_words_utf8[] = {
        "\xD0\xB8",                 /* и */
        "\xD0\xB2",                 /* в */
        "\xD0\xBD\xD0\xB0",         /* на */
        "\xD0\xBD\xD0\xB5",         /* не */
        "\xD1\x87\xD1\x82\xD0\xBE", /* что */
        "\xD1\x8D\xD1\x82\xD0\xBE", /* это */
        "\xD1\x81",                 /* с */
        "\xD0\xBF\xD0\xBE",         /* по */
        "\xD0\xBA\xD0\xB0\xD0\xBA", /* как */
        "\xD0\xBE\xD0\xBD",         /* он */
        "\xD0\xBE\xD0\xBD\xD0\xB0", /* она */
        "\xD0\xBD\xD0\xBE",         /* но */
        "\xD0\xB7\xD0\xB0",         /* за */
        "\xD0\xB8\xD0\xB7",         /* из */
        "\xD0\xBE\xD1\x82"          /* от */
    };
    int score = 0, i;
    if (cat == 0)
    {
        score += g_utf8_category_score(text, 1) * 0;
        score += g_utf8_category_score(text, 2) * 0;
        for (i = 0; i < (int)(sizeof(latin_words) / sizeof(latin_words[0])); i++)
        {
            const char *w = latin_words[i];
            size_t wl = strlen(w);
            const char *p = text;
            while ((p = strstr(p, w)) != NULL)
            {
                int before = p == text || !isalpha((unsigned char)p[-1]);
                int after = !isalpha((unsigned char)p[wl]);
                if (before && after) score += 6;
                p += wl;
            }
        }
    }
    else if (cat == 1)
    {
        score += g_utf8_category_score(text, 1) / 2;
        for (i = 0; i < (int)(sizeof(greek_words_utf8) / sizeof(greek_words_utf8[0])); i++)
            score += g_count_utf8_substr(text, greek_words_utf8[i]) * 8;
    }
    else
    {
        score += g_utf8_category_score(text, 2) / 2;
        for (i = 0; i < (int)(sizeof(russian_words_utf8) / sizeof(russian_words_utf8[0])); i++)
            score += g_count_utf8_substr(text, russian_words_utf8[i]) * 8;
    }
    return score;
}

static int g_text_has_high_bytes(const unsigned char *raw, size_t len)
{
    size_t i;
    int n = 0;
    for (i = 0; i < len; i++)
        if (raw[i] >= 0x80) n++;
    return n > 0;
}

static char *g_decode_text(const unsigned char *raw, size_t len)
{
    if (!raw) return g_strdup("");
    if (len >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF)
    {
        char *out = (char *)malloc(len);
        if (!out) return g_strdup("");
        memcpy(out, raw + 3, len - 3);
        out[len - 3] = 0;
        return out;
    }
    if (len >= 2 && raw[0] == 0xFF && raw[1] == 0xFE)
        return g_decode_utf16(raw, len, 1);
    if (len >= 2 && raw[0] == 0xFE && raw[1] == 0xFF)
        return g_decode_utf16(raw, len, 0);
    if (utf8_valid(raw, len))
    {
        char *out = (char *)malloc(len + 1);
        if (!out) return g_strdup("");
        memcpy(out, raw, len);
        out[len] = 0;
        return out;
    }
    if (!g_text_has_high_bytes(raw, len))
    {
        char *out = (char *)malloc(len + 1);
        size_t i, u = 0;
        if (!out) return g_strdup("");
        for (i = 0; i < len; i++)
            if (raw[i] != 0) out[u++] = (char)raw[i];
        out[u] = 0;
        return out;
    }
    {
        char *c1252 = g_decode_cp(raw, len, cp1252_tab);
        char *c1253 = g_decode_cp(raw, len, cp1253_tab);
        char *c1251 = g_decode_cp(raw, len, cp1251_tab);
        int s0 = g_score_encoding_candidate(c1252, 0);
        int s1 = g_score_encoding_candidate(c1253, 1);
        int s2 = g_score_encoding_candidate(c1251, 2);
        char *chosen;
        if (s1 > s0 && s1 >= s2) { chosen = c1253; free(c1252); free(c1251); }
        else if (s2 > s0 && s2 > s1) { chosen = c1251; free(c1252); free(c1253); }
        else { chosen = c1252; free(c1253); free(c1251); }
        return chosen;
    }
}

static const char *g_detect_lang(const char *text)
{
    static const char *const en[] = { "the","and","you","with","this","that","from","press","move","game","attack","jump" };
    static const char *const es[] = { "el","los","las","que","una","por","para","con","del","juego","atacar","saltar","especial","personaje" };
    static const char *const it[] = { "il","che","per","non","una","sono","del","della","gioco","premere","attacco","salto","personaggio" };
    static const char *const pt[] = { "os","as","que","uma","por","para","com","dos","das","jogo","ataque","pular","personagem" };
    static const char *const fr[] = { "le","la","les","de","des","que","en","un","une","pour","avec","pas","est","jeu","attaque","saut" };
    static const char *const de[] = { "der","die","das","und","ist","nicht","mit","fur","den","dem","ein","eine","spiel","angriff","sprung" };
    int s_en, s_es, s_it, s_pt, s_fr, s_de, best;
    const char *lang = "en";
    if (g_utf8_category_score(text, 3) > 8) return "ja";
    if (g_utf8_category_score(text, 1) > 18) return "el";
    if (g_utf8_category_score(text, 2) > 18) return "ru";
    s_en = g_word_count_ascii(text, en, (int)(sizeof(en) / sizeof(en[0])));
    s_es = g_word_count_ascii(text, es, (int)(sizeof(es) / sizeof(es[0])));
    s_it = g_word_count_ascii(text, it, (int)(sizeof(it) / sizeof(it[0])));
    s_pt = g_word_count_ascii(text, pt, (int)(sizeof(pt) / sizeof(pt[0])));
    s_fr = g_word_count_ascii(text, fr, (int)(sizeof(fr) / sizeof(fr[0])));
    s_de = g_word_count_ascii(text, de, (int)(sizeof(de) / sizeof(de[0])));
    best = s_en;
    if (s_es > best) { best = s_es; lang = "es"; }
    if (s_it > best) { best = s_it; lang = "it"; }
    if (s_pt > best) { best = s_pt; lang = "pt"; }
    if (s_fr > best) { best = s_fr; lang = "fr"; }
    if (s_de > best) { best = s_de; lang = "de"; }
    return lang;
}

/* Truncate a UTF-8 string to at most max bytes without cutting a sequence. */
static void g_utf8_copy(char *dst, size_t cap, const char *src, size_t max_bytes)
{
    size_t n, i, last;
    if (!dst || cap == 0) return;
    dst[0] = 0;
    if (!src) return;
    n = strlen(src);
    if (max_bytes < n) n = max_bytes;
    if (n >= cap) n = cap - 1;
    /* back off to a lead byte boundary */
    i = n;
    while (i > 0 && ((unsigned char)src[i] & 0xC0) == 0x80) i--;
    if (i < n)
    {
        size_t need = 1;
        unsigned char c = (unsigned char)src[i];
        if ((c & 0xE0) == 0xC0) need = 2;
        else if ((c & 0xF0) == 0xE0) need = 3;
        else if ((c & 0xF8) == 0xF0) need = 4;
        if (i + need > n) n = i;
    }
    last = n;
    memcpy(dst, src, last);
    dst[last] = 0;
}

/* ======================================================================== */
/* Pak reader and unified game source                                       */
/* ======================================================================== */

typedef struct
{
    char *name;
    uint64_t start;
    uint64_t size;
    int part;              /* 1 = in "<pak>.001" */
} g_pak_entry;

typedef struct
{
    FILE *f;
    uint64_t size;
    g_pak_entry *entries;
    int count;
    int cap;
    FILE *f2;              /* second part of a split Final Fight LNS pak */
} g_pak;

typedef struct
{
    int is_pak;
    int data_is_root;      /* folder passed is the data/ directory itself */
    char root[1400];
    g_pak pak;
    char error[256];
} g_source;

static int g_seek64(FILE *f, uint64_t off)
{
#ifdef _WIN32
    return _fseeki64(f, (long long)off, SEEK_SET);
#else
    return fseeko(f, (off_t)off, SEEK_SET);
#endif
}

static uint64_t g_ftell64(FILE *f)
{
#ifdef _WIN32
    return (uint64_t)_ftelli64(f);
#else
    return (uint64_t)ftello(f);
#endif
}

static uint32_t g_rd32(const unsigned char *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

static int g_pak_sig_matches(FILE *f, uint64_t off, const char *name)
{
    unsigned char m[8];
    const char *dot = strrchr(name, '.');
    const unsigned char *sig = NULL;
    size_t n = 0;
    if (!dot) return 0;
    dot++;
    if (g_ci_equal(dot, "gif")) { sig = (const unsigned char *)"GIF8"; n = 4; }
    else if (g_ci_equal(dot, "png")) { sig = (const unsigned char *)"\x89PNG\r\n\x1a\n"; n = 8; }
    else if (g_ci_equal(dot, "ogg")) { sig = (const unsigned char *)"OggS"; n = 4; }
    else if (g_ci_equal(dot, "wav")) { sig = (const unsigned char *)"RIFF"; n = 4; }
    else if (g_ci_equal(dot, "bmp")) { sig = (const unsigned char *)"BM"; n = 2; }
    else if (g_ci_equal(dot, "jpg") || g_ci_equal(dot, "jpeg"))
    { sig = (const unsigned char *)"\xff\xd8\xff"; n = 3; }
    if (!sig) return 0;
    if (g_seek64(f, off) || fread(m, 1, n, f) != n) return 0;
    return memcmp(m, sig, n) == 0;
}

static int g_pak_entry_cmp(const void *a, const void *b)
{
    const g_pak_entry *ea = (const g_pak_entry *)a;
    const g_pak_entry *eb = (const g_pak_entry *)b;
    return strcmp(ea->name, eb->name);
}

/* Append the directory of "<pak>.001" (split Final Fight LNS pak). */
static int g_pak_open_split(g_pak *pak, const char *path)
{
    char partname[2048], name[1024];
    unsigned char b[12];
    uint64_t size, pos;
    int before = pak->count;

    snprintf(partname, sizeof(partname), "%s.001", path);
    pak->f2 = fopen(partname, "rb");
    if (!pak->f2) return 0;
    if (fread(b, 1, 8, pak->f2) != 8 || memcmp(b, "PACK", 4) || g_rd32(b + 4) != 0x00010100)
        return 0;
#ifdef _WIN32
    if (_fseeki64(pak->f2, 0, SEEK_END) != 0) return 0;
#else
    if (fseeko(pak->f2, 0, SEEK_END) != 0) return 0;
#endif
    size = g_ftell64(pak->f2);
    if (size < 12 || g_seek64(pak->f2, size - 4) || fread(b, 1, 4, pak->f2) != 4)
        return 0;
    pos = g_rd32(b);
    if (pos < 8 || pos >= size - 4 || g_seek64(pak->f2, pos))
        return 0;
    while (pos + 12 < size - 4 && pak->count < 2000000)
    {
        uint32_t len;
        size_t nlen, i;
        if (fread(b, 1, 12, pak->f2) != 12) break;
        len = g_rd32(b);
        if (len <= 12 || len > 12 + sizeof(name)) break;
        nlen = (size_t)len - 12;
        if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
        if (fread(name, 1, nlen, pak->f2) != nlen) break;
        name[nlen] = 0;
        pos += len;
        if (pak->count >= pak->cap)
        {
            int nc = pak->cap ? pak->cap * 2 : 1024;
            pak->entries = (g_pak_entry *)g_xrealloc(pak->entries,
                                                     (size_t)nc * sizeof(g_pak_entry));
            pak->cap = nc;
        }
        for (i = 0; name[i]; i++)
        {
            unsigned char c = (unsigned char)name[i];
            if (c == '\\') name[i] = '/';
            else if (c >= 'A' && c <= 'Z') name[i] = (char)(c - 'A' + 'a');
        }
        pak->entries[pak->count].name = g_strdup(name);
        pak->entries[pak->count].start = g_rd32(b + 4);
        pak->entries[pak->count].size = g_rd32(b + 8);
        pak->entries[pak->count].part = 1;
        pak->count++;
    }
    return pak->count > before;
}

static int g_pak_open(g_pak *pak, const char *path, char *err, size_t err_cap)
{
    unsigned char hdr[8], b[12];
    uint64_t size, pos, shift = 0;
    uint32_t dir;

    memset(pak, 0, sizeof(*pak));
    if (err && err_cap) err[0] = 0;
    pak->f = fopen(path, "rb");
    if (!pak->f) { if (err) snprintf(err, err_cap, "cannot open pak"); return 0; }
    if (fread(hdr, 1, 8, pak->f) != 8)
    {
        if (err) snprintf(err, err_cap, "short pak header");
        goto fail;
    }
    if (!memcmp(hdr, "SPAK", 4))
    {
        if (err) snprintf(err, err_cap, "unsupported SPAK/encrypted container");
        goto fail;
    }
    if (memcmp(hdr, "PACK", 4) && memcmp(hdr, "\x1d\x11\x14\x7f", 4))
    {
        if (err) snprintf(err, err_cap, "not a PACK/OpenBOR pak");
        goto fail;
    }
    if (g_rd32(hdr + 4) != 0 && g_rd32(hdr + 4) != 0x00010100)
    {
        if (err) snprintf(err, err_cap, "unsupported PACK version");
        goto fail;
    }
#ifdef _WIN32
    if (_fseeki64(pak->f, 0, SEEK_END) != 0)
#else
    if (fseeko(pak->f, 0, SEEK_END) != 0)
#endif
    {
        if (err) snprintf(err, err_cap, "seek failed");
        goto fail;
    }
    size = g_ftell64(pak->f);
    pak->size = size;
    if (size < 12 || g_seek64(pak->f, size - 4) || fread(b, 1, 4, pak->f) != 4)
    {
        if (err) snprintf(err, err_cap, "short pak directory");
        goto fail;
    }
    dir = g_rd32(b);
    if (dir < 8 || (uint64_t)dir >= size - 4 || g_seek64(pak->f, dir))
    {
        if (err) snprintf(err, err_cap, "bad pak directory offset");
        goto fail;
    }
    {
        uint32_t first_start = 0, first_len = 0;
        if (g_seek64(pak->f, dir) == 0 && fread(b, 1, 12, pak->f) == 12)
        {
            first_len = g_rd32(b);
            first_start = g_rd32(b + 4);
        }
        if (first_start > 8)
        {
            int biased = (uint64_t)first_start > size;
            if (!biased && first_len > 12 && first_len <= 12 + 1024)
            {
                char fname[1024];
                size_t nlen = (size_t)first_len - 12;
                if (nlen < sizeof(fname) && fread(fname, 1, nlen, pak->f) == nlen)
                {
                    fname[nlen - 1] = 0;
                    biased = g_pak_sig_matches(pak->f, 8, fname) &&
                             !g_pak_sig_matches(pak->f, (uint64_t)first_start, fname);
                }
            }
            if (biased) shift = (uint64_t)first_start - 8;
        }
        if (g_seek64(pak->f, dir) != 0)
        {
            if (err) snprintf(err, err_cap, "pak directory seek failed");
            goto fail;
        }
    }
    pos = dir;
    while (pos + 12 < size - 4 && pak->count < 2000000)
    {
        uint32_t len, start, fsize;
        char name[1024];
        size_t nlen, i;
        if (fread(b, 1, 12, pak->f) != 12) break;
        len = g_rd32(b); start = g_rd32(b + 4); fsize = g_rd32(b + 8);
        if (len <= 12 || len > 12 + sizeof(name)) break;
        {
            uint64_t start64 = start;
            if (shift)
            {
                if (start64 < shift) break;
                start64 -= shift;
            }
            nlen = (size_t)len - 12;
            if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
            if (fread(name, 1, nlen, pak->f) != nlen) break;
            name[nlen] = 0;
            pos += len;
            if (pak->count >= pak->cap)
            {
                int nc = pak->cap ? pak->cap * 2 : 1024;
                pak->entries = (g_pak_entry *)g_xrealloc(pak->entries,
                                                          (size_t)nc * sizeof(g_pak_entry));
                pak->cap = nc;
            }
            for (i = 0; name[i]; i++)
            {
                unsigned char c = (unsigned char)name[i];
                if (c == '\\') name[i] = '/';
                else if (c >= 'A' && c <= 'Z') name[i] = (char)(c - 'A' + 'a');
            }
            pak->entries[pak->count].name = g_strdup(name);
            pak->entries[pak->count].start = start64;
            pak->entries[pak->count].size = fsize;
            pak->entries[pak->count].part = 0;
            pak->count++;
        }
    }
    if (g_rd32(hdr + 4) == 0x00010100 && !g_pak_open_split(pak, path))
    {
        if (err) snprintf(err, err_cap, "cannot read the second part (.001) of this split pak");
        goto fail;
    }
    if (pak->count > 1)
        qsort(pak->entries, (size_t)pak->count, sizeof(g_pak_entry), g_pak_entry_cmp);
    if (pak->count <= 0)
    {
        if (err) snprintf(err, err_cap, "pak has no directory entries");
        goto fail;
    }
    return 1;

fail:
    if (pak->f) fclose(pak->f);
    pak->f = NULL;
    if (pak->f2) fclose(pak->f2);
    while (pak->count > 0)
    {
        pak->count--;
        free(pak->entries[pak->count].name);
    }
    free(pak->entries);
    memset(pak, 0, sizeof(*pak));
    return 0;
}

static void g_pak_close(g_pak *pak)
{
    int i;
    if (!pak) return;
    for (i = 0; i < pak->count; i++)
        free(pak->entries[i].name);
    free(pak->entries);
    if (pak->f) fclose(pak->f);
    if (pak->f2) fclose(pak->f2);
    memset(pak, 0, sizeof(*pak));
}

static g_pak_entry *g_pak_find(g_pak *pak, const char *rel)
{
    char want[1024];
    g_pak_entry key;
    if (!pak || !rel) return NULL;
    snprintf(want, sizeof(want), "%s", rel);
    g_lower_slash(want);
    key.name = want;
    return (g_pak_entry *)bsearch(&key, pak->entries, (size_t)pak->count,
                                  sizeof(g_pak_entry), g_pak_entry_cmp);
}

static int g_pak_read(g_pak *pak, g_pak_entry *e, unsigned char **data, size_t *len)
{
    unsigned char *buf;
    *data = NULL;
    *len = 0;
    if (!pak || !e || e->size == 0 || e->size > 256ULL * 1024 * 1024)
        return 0;
    buf = (unsigned char *)malloc((size_t)e->size + 1);
    if (!buf) return 0;
    FILE *from = e->part ? pak->f2 : pak->f;
    if (!from || g_seek64(from, e->start) || fread(buf, 1, (size_t)e->size, from) != (size_t)e->size)
    {
        free(buf);
        return 0;
    }
    buf[e->size] = 0;
    *data = buf;
    *len = (size_t)e->size;
    return 1;
}

static int g_source_open(g_source *src, const char *path)
{
    memset(src, 0, sizeof(*src));
    if (g_is_dir(path))
    {
        char probe[1600];
        src->is_pak = 0;
        g_join(probe, sizeof(probe), path, "data/models.txt");
        if (g_is_file(probe))
        {
            g_fullpath(path, src->root, sizeof(src->root));
            src->data_is_root = 0;
            return 1;
        }
        g_join(probe, sizeof(probe), path, "models.txt");
        if (g_is_file(probe))
        {
            char parent[1400];
            g_dirname(path, parent, sizeof(parent));
            g_fullpath(parent, src->root, sizeof(src->root));
            src->data_is_root = 1;
            return 1;
        }
        snprintf(src->error, sizeof(src->error), "folder has no data/models.txt");
        return 0;
    }
    src->is_pak = 1;
    if (!g_pak_open(&src->pak, path, src->error, sizeof(src->error)))
        return 0;
    g_fullpath(path, src->root, sizeof(src->root));
    return 1;
}

static void g_source_close(g_source *src)
{
    if (src->is_pak)
        g_pak_close(&src->pak);
    memset(src, 0, sizeof(*src));
}

static int g_source_read(g_source *src, const char *rel, unsigned char **data, size_t *len)
{
    *data = NULL;
    *len = 0;
    if (!src || !rel) return 0;
    if (src->is_pak)
    {
        g_pak_entry *e = g_pak_find(&src->pak, rel);
        if (!e) return 0;
        return g_pak_read(&src->pak, e, data, len);
    }
    {
        char path[2200];
        const char *r = rel;
        if (src->data_is_root && !strncasecmp(r, "data/", 5))
            r += 5;
        g_join(path, sizeof(path), src->root, r);
        {
            size_t l = 0;
            char *buf = g_read_file(path, &l);
            if (!buf) return 0;
            *data = (unsigned char *)buf;
            *len = l;
            return 1;
        }
    }
}

/* ======================================================================== */
/* Dynamic collections                                                      */
/* ======================================================================== */

/* gi_info does not expose capacity; keep our own wrapper around gi_info. */
typedef struct
{
    gi_info info;
    int char_cap;
    int ctrl_cap;
    int img_cap;
    int note_cap;
} g_info;

static void g_info_free(g_info *gi)
{
    gi_info_free(&gi->info);
    memset(gi, 0, sizeof(*gi));
}

static gi_move *g_char_add_move(gi_character *ch)
{
    gi_move *n;
    if (ch->move_count >= ch->move_cap)
    {
        int nc = ch->move_cap ? ch->move_cap * 2 : 16;
        n = (gi_move *)g_xrealloc(ch->moves, (size_t)nc * sizeof(*n));
        ch->moves = n;
        ch->move_cap = nc;
    }
    n = &ch->moves[ch->move_count++];
    memset(n, 0, sizeof(*n));
    return n;
}

static void g_info_add_control(g_info *gi, const char *button, const char *action)
{
    gi_control *c;
    int i;
    if (!button || !button[0] || !action || !action[0])
        return;
    for (i = 0; i < gi->info.control_count; i++)
        if (g_ci_equal(gi->info.controls[i].button, button) &&
            g_ci_equal(gi->info.controls[i].action, action))
            return;
    if (gi->info.control_count >= gi->ctrl_cap)
    {
        int nc = gi->ctrl_cap ? gi->ctrl_cap * 2 : 32;
        gi->info.controls = (gi_control *)g_xrealloc(gi->info.controls,
                                                     (size_t)nc * sizeof(gi_control));
        gi->ctrl_cap = nc;
    }
    c = &gi->info.controls[gi->info.control_count++];
    memset(c, 0, sizeof(*c));
    g_utf8_copy(c->button, sizeof(c->button), button, sizeof(c->button) - 1);
    g_utf8_copy(c->action, sizeof(c->action), action, sizeof(c->action) - 1);
}

static void g_info_add_image(g_info *gi, const char *file, const char *kind)
{
    gi_image *im;
    int i;
    if (!file || !file[0]) return;
    for (i = 0; i < gi->info.image_count; i++)
        if (g_ci_equal(gi->info.images[i].file, file))
            return;
    if (gi->info.image_count >= gi->img_cap)
    {
        int nc = gi->img_cap ? gi->img_cap * 2 : 32;
        gi->info.images = (gi_image *)g_xrealloc(gi->info.images,
                                                 (size_t)nc * sizeof(gi_image));
        gi->img_cap = nc;
    }
    im = &gi->info.images[gi->info.image_count++];
    memset(im, 0, sizeof(*im));
    g_utf8_copy(im->file, sizeof(im->file), file, sizeof(im->file) - 1);
    g_utf8_copy(im->kind, sizeof(im->kind), kind ? kind : "other", sizeof(im->kind) - 1);
}

static void g_info_add_note(g_info *gi, const char *file, const char *lang, const char *excerpt)
{
    gi_note *nt;
    int i;
    if (!file || !file[0]) return;
    for (i = 0; i < gi->info.note_count; i++)
        if (g_ci_equal(gi->info.notes[i].file, file))
            return;
    if (gi->info.note_count >= gi->note_cap)
    {
        int nc = gi->note_cap ? gi->note_cap * 2 : 16;
        gi->info.notes = (gi_note *)g_xrealloc(gi->info.notes,
                                               (size_t)nc * sizeof(gi_note));
        gi->note_cap = nc;
    }
    nt = &gi->info.notes[gi->info.note_count++];
    memset(nt, 0, sizeof(*nt));
    g_utf8_copy(nt->file, sizeof(nt->file), file, sizeof(nt->file) - 1);
    g_utf8_copy(nt->lang, sizeof(nt->lang), lang ? lang : "en", sizeof(nt->lang) - 1);
    g_utf8_copy(nt->excerpt, sizeof(nt->excerpt), excerpt ? excerpt : "",
                sizeof(nt->excerpt) - 1);
}

typedef struct
{
    char display[1200];
    char abs_path[1400];
    char rel[1024];
    int is_pak;
    int data_idx;
} g_img_src;

typedef struct
{
    g_img_src *items;
    int count, cap;
} g_img_list;

static void g_img_list_add(g_img_list *list, const char *display, const char *abs_path,
                           const char *rel, int is_pak, int data_idx)
{
    g_img_src *im;
    int i;
    for (i = 0; i < list->count; i++)
        if (g_ci_equal(list->items[i].display, display))
            return;
    if (list->count >= list->cap)
    {
        int nc = list->cap ? list->cap * 2 : 32;
        list->items = (g_img_src *)g_xrealloc(list->items,
                                              (size_t)nc * sizeof(g_img_src));
        list->cap = nc;
    }
    im = &list->items[list->count++];
    memset(im, 0, sizeof(*im));
    g_utf8_copy(im->display, sizeof(im->display), display, sizeof(im->display) - 1);
    g_utf8_copy(im->abs_path, sizeof(im->abs_path), abs_path ? abs_path : "",
                sizeof(im->abs_path) - 1);
    g_utf8_copy(im->rel, sizeof(im->rel), rel ? rel : "", sizeof(im->rel) - 1);
    im->is_pak = is_pak;
    im->data_idx = data_idx;
}

typedef struct
{
    g_img_src *items;
    int count, cap;
    time_t data_mtime;
} g_doc_state;

typedef struct
{
    char display[1200];
    char *text;
    char lang[8];
    int data_idx;
    int is_image;
    int bytes;
    char error[256];
} g_doc;

typedef struct
{
    g_doc *items;
    int count, cap;
} g_doc_list;

static void g_doc_list_add(g_doc_list *list, const char *display, char *text,
                           const char *lang, int data_idx, int is_image, int bytes)
{
    g_doc *d;
    if (list->count >= list->cap)
    {
        int nc = list->cap ? list->cap * 2 : 32;
        list->items = (g_doc *)g_xrealloc(list->items, (size_t)nc * sizeof(g_doc));
        list->cap = nc;
    }
    d = &list->items[list->count++];
    memset(d, 0, sizeof(*d));
    g_utf8_copy(d->display, sizeof(d->display), display, sizeof(d->display) - 1);
    d->text = text;
    snprintf(d->lang, sizeof(d->lang), "%s", lang ? lang : "en");
    d->data_idx = data_idx;
    d->is_image = is_image;
    d->bytes = bytes;
}

typedef struct
{
    char name[256];
    char input[128];
    char input_display[128];
    char char_hint[256];
    int has_input;
    int source_kind; /* 0 txt, 1 image */
    char file[1200];
    double base_conf;
    int ocr_low;
} g_doc_move;

typedef struct
{
    g_doc_move *items;
    int count, cap;
} g_doc_move_list;


static int g_image_name_ok(const char *name);
static int g_name_rejected(const char *name);
static int g_is_generic_label(const char *s);
static int g_is_movelist_only_filename(const char *display);
static int g_levenshtein(const char *a, const char *b);
static int g_word_count(const char *s);
static const char *g_ci_strstr(const char *hay, const char *needle);
static int g_line_is_pure_input(const char *line, const gi_info *info);
static int g_is_nonmove_doc(const char *display);

static void g_clean_move_name(const char *src, char *dst, size_t cap)
{
    char work[512];
    size_t n;
    int space = 0;
    size_t u = 0;
    if (!dst || cap == 0) { return; }
    if (!src) { dst[0] = 0; return; }
    snprintf(work, sizeof(work), "%s", src);
    dst[0] = 0;
    src = work;
    while (*src && isspace((unsigned char)*src)) src++;
    for (; *src && u + 1 < cap; src++)
    {
        if (isspace((unsigned char)*src))
        {
            space = u > 0;
            continue;
        }
        if (space) { dst[u++] = ' '; space = 0; }
        dst[u++] = *src;
    }
    while (u > 0 && (dst[u - 1] == ' ' || dst[u - 1] == '\t')) u--;
    dst[u] = 0;
    for (;;)
    {
        unsigned char c0 = (unsigned char)dst[0];
        unsigned char c1 = (unsigned char)dst[1];
        if (c0 == 0) break;
        if (c0 < 0x80 && !isalnum(c0))
        {
            memmove(dst, dst + 1, strlen(dst));
            continue;
        }
        if (c0 == 0xC2 && c1 >= 0x80)
        {
            memmove(dst, dst + 2, strlen(dst + 2) + 1);
            continue;
        }
        if (c0 == 0xE2 && c1 == 0x80)
        {
            size_t rm = 3;
            if (strlen(dst) < rm) rm = strlen(dst);
            memmove(dst, dst + rm, strlen(dst + rm) + 1);
            continue;
        }
        break;
    }
    {
        static const char *const noises[] = {
            "lm", "il", "img", "mm", "fgg", "f{", "fl", "l", "i", "|", "[lm",
            "[mm", "[img", "[il", "lmi", "hmm", "1m", "im", "ll", "ml", NULL
        };
        for (;;)
        {
            char first[16];
            size_t fl = 0;
            const char *sp;
            int k, found = 0;
            while (dst[fl] && !isspace((unsigned char)dst[fl]) && fl + 1 < sizeof(first))
            {
                first[fl] = dst[fl];
                fl++;
            }
            first[fl] = 0;
            sp = dst + fl;
            while (*sp && isspace((unsigned char)*sp)) sp++;
            if (!first[0] || !*sp) break;
            for (k = 0; noises[k]; k++)
                if (!strcasecmp(first, noises[k])) { found = 1; break; }
            if (!found && fl <= 2 && islower((unsigned char)first[0])) found = 1;
            if (!found) break;
            memmove(dst, sp, strlen(sp) + 1);
        }
    }
    n = strlen(dst);
    while (n > 0 && (dst[n - 1] == '*' || dst[n - 1] == '.' || dst[n - 1] == ';' ||
                     dst[n - 1] == ',')) dst[--n] = 0;
    {
        size_t k;
        for (k = 1; k + 1 < n; k++)
        {
            if (dst[k] == '-' && dst[k - 1] == ' ' && dst[k + 1] != ' ')
            {
                memmove(dst + k - 1, dst + k, strlen(dst + k) + 1);
                n--;
                k--;
            }
        }
    }
    {
        int opens = 0, closes = 0;
        size_t k;
        for (k = 0; k < n; k++)
        {
            if (dst[k] == '(') opens++;
            else if (dst[k] == ')') closes++;
        }
        while (n > 0 && dst[n - 1] == ')' && closes > opens)
        {
            dst[--n] = 0;
            closes--;
        }
    }
    while (n > 0 && dst[n - 1] == ' ') dst[--n] = 0;
    if (n > 3 && dst[n - 1] == ')')
    {
        int depth = 0;
        size_t k;
        for (k = n; k > 0; k--)
        {
            if (dst[k - 1] == ')') depth++;
            else if (dst[k - 1] == '(')
            {
                depth--;
                if (depth == 0)
                {
                    char inner[160];
                    size_t il = n - k - 1;
                    if (il >= sizeof(inner)) il = sizeof(inner) - 1;
                    memcpy(inner, dst + k, il);
                    inner[il] = 0;
                    if ((g_word_count(inner) > 2 || g_ci_strstr(inner, "block") ||
                         g_ci_strstr(inner, "hit") || g_ci_strstr(inner, "only") ||
                         g_ci_strstr(inner, "after") || g_ci_strstr(inner, "during") ||
                         !strcmp(inner, "2x")) && k > 2)
                    {
                        while (k > 1 && dst[k - 2] == ' ') k--;
                        dst[k - 1] = 0;
                        n = strlen(dst);
                    }
                    break;
                }
            }
        }
    }
}

static void g_doc_move_add(g_doc_move_list *list, const char *name, const char *input,
                           const char *input_display, const char *char_hint, int has_input,
                           int source_kind, const char *file, double base_conf, int ocr_low)
{
    g_doc_move *dm;
    char tmp[256];
    if (!name) return;
    g_utf8_copy(tmp, sizeof(tmp), name, sizeof(tmp) - 1);
    g_trim_inplace(tmp);
    g_clean_move_name(tmp, tmp, sizeof(tmp));
    if (strlen(tmp) < 2) return;
    if (g_name_rejected(tmp)) return;
    if (source_kind == 1 && !g_image_name_ok(tmp)) return;
    {
        int di;
        for (di = 0; di < list->count; di++)
            if (!strcasecmp(list->items[di].name, tmp) &&
                !strcasecmp(list->items[di].input, input ? input : "") &&
                !strcasecmp(list->items[di].char_hint, char_hint ? char_hint : ""))
                return;
    }
    if (list->count >= list->cap)
    {
        int nc = list->cap ? list->cap * 2 : 64;
        list->items = (g_doc_move *)g_xrealloc(list->items, (size_t)nc * sizeof(g_doc_move));
        list->cap = nc;
    }
    dm = &list->items[list->count++];
    memset(dm, 0, sizeof(*dm));
    g_utf8_copy(dm->name, sizeof(dm->name), tmp, sizeof(dm->name) - 1);
    g_utf8_copy(dm->input, sizeof(dm->input), input ? input : "", sizeof(dm->input) - 1);
    g_utf8_copy(dm->input_display, sizeof(dm->input_display), input_display ? input_display : "",
                sizeof(dm->input_display) - 1);
    g_utf8_copy(dm->char_hint, sizeof(dm->char_hint), char_hint ? char_hint : "",
                sizeof(dm->char_hint) - 1);
    dm->has_input = has_input;
    dm->source_kind = source_kind;
    g_utf8_copy(dm->file, sizeof(dm->file), file ? file : "", sizeof(dm->file) - 1);
    dm->base_conf = base_conf;
    dm->ocr_low = ocr_low;
}

/* ======================================================================== */
/* Filesystem scanning                                                      */
/* ======================================================================== */

typedef struct
{
    g_doc_list *docs;
    g_img_list *images;
    time_t *mtime;
    const char *exe_dir;
} g_scan_ctx;

static int g_ext_in(const char *name, const char *const *exts, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (g_ends_with_ci(name, exts[i]))
            return 1;
    return 0;
}

static int g_is_image_name(const char *name)
{
    static const char *const exts[] = { ".png", ".jpg", ".jpeg", ".gif" };
    return g_ext_in(name, exts, 4);
}

static int g_is_text_doc_name(const char *name)
{
    static const char *const exts[] = { ".txt", ".nfo", ".md", ".ini" };
    return g_ext_in(name, exts, 4);
}

static int g_is_external_doc_name(const char *name)
{
    static const char *const exts[] = { ".pdf", ".docx", ".html", ".htm", ".rtf" };
    return g_ext_in(name, exts, 5);
}

static int g_is_extensionless_name(const char *name)
{
    const char *b = g_basename(name ? name : "");
    return b[0] != 0 && strchr(b, '.') == NULL;
}

static int g_is_doc_name(const char *name)
{
    return g_is_text_doc_name(name) || g_is_external_doc_name(name) ||
           g_is_extensionless_name(name);
}

static int g_find_doc_helper(const char *exe_dir, char *out, size_t cap)
{
    const char *env;
    char cand[2000];
    if (!out || cap == 0) return 0;
    out[0] = 0;
    env = getenv("ROMSETBOR_DOC_HELPER");
    if (!env || !env[0]) env = getenv("GAMEINFO_DOC_HELPER");
    if (env && env[0] && g_is_file(env))
    {
        snprintf(out, cap, "%s", env);
        return 1;
    }
    if (exe_dir && exe_dir[0])
    {
        snprintf(cand, sizeof(cand), "%s/tools/gameinfo_doc_helper.py", exe_dir);
        g_slash(cand);
        if (g_is_file(cand)) { snprintf(out, cap, "%s", cand); return 1; }
        snprintf(cand, sizeof(cand), "%s/gameinfo_doc_helper.py", exe_dir);
        g_slash(cand);
        if (g_is_file(cand)) { snprintf(out, cap, "%s", cand); return 1; }
    }
    if (g_is_file(cand)) { snprintf(out, cap, "%s", cand); return 1; }
    if (g_is_file(cand)) { snprintf(out, cap, "%s", cand); return 1; }
    return 0;
}

static int g_find_python(char *out, size_t cap)
{
    const char *env;
    if (!out || cap == 0) return 0;
    out[0] = 0;
    env = getenv("ROMSETBOR_PYTHON");
    if (!env || !env[0]) env = getenv("PYTHON");
    if (env && env[0] && g_is_file(env))
    {
        snprintf(out, cap, "%s", env);
        return 1;
    }
#ifdef _WIN32
    {
        char found[MAX_PATH];
        DWORD r = SearchPathA(NULL, "python.exe", NULL, MAX_PATH, found, NULL);
        if (r > 0 && r < MAX_PATH)
        {
            snprintf(out, cap, "%s", found);
            return 1;
        }
        r = SearchPathA(NULL, "python3.exe", NULL, MAX_PATH, found, NULL);
        if (r > 0 && r < MAX_PATH)
        {
            snprintf(out, cap, "%s", found);
            return 1;
        }
    }
#endif
    snprintf(out, cap, "python");
    return 1;
}

#ifdef _WIN32
static void g_trim_reason(char *s)
{
    size_t n;
    if (!s) return;
    g_trim_inplace(s);
    n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'))
        s[--n] = 0;
    for (n = 0; s[n]; n++)
        if (s[n] == '\n' || s[n] == '\r' || s[n] == '\t') s[n] = ' ';
    g_trim_inplace(s);
}
#endif

static char *g_run_doc_helper(const char *helper, const char *python,
                              const char *path, char *reason, size_t reason_cap)
{
    char tess_exe[1024] = "", tess_data[1024] = "";
    char out_path[1600], err_path[1600], cmdline[6000];
    static int seq = 0;
    const char *tmp = getenv("TEMP");
    int timeout_ms = 120000;
    const char *te = getenv("ROMSETBOR_DOC_TIMEOUT");
    char langs[64] = "eng";
    const char *le = getenv("ROMSETBOR_DOC_LANGS");
    if (!tmp || !tmp[0]) tmp = getenv("TMP");
    if (!tmp || !tmp[0]) tmp = ".";
    if (te && atoi(te) >= 5 && atoi(te) <= 900) timeout_ms = atoi(te) * 1000;
    if (le && le[0]) snprintf(langs, sizeof(langs), "%s", le);
    gi_ocr_get_tool(tess_exe, sizeof(tess_exe), tess_data, sizeof(tess_data));
    seq++;
    snprintf(out_path, sizeof(out_path), "%s/romsetbor_doc_%d_%d.out", tmp, (int)g_getpid(), seq);
    snprintf(err_path, sizeof(err_path), "%s/romsetbor_doc_%d_%d.err", tmp, (int)g_getpid(), seq);
    snprintf(cmdline, sizeof(cmdline), "\"%s\" \"%s\" \"%s\" \"%s\" \"%s\" \"%s\"",
             python, helper, path, tess_exe, tess_data, langs);
#ifdef _WIN32
    {
        char *text = NULL;
        SECURITY_ATTRIBUTES sa;
        HANDLE hOut, hErr, hNul;
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        DWORD code = 1;
        DWORD wr;
        int timed_out = 0;
        memset(&sa, 0, sizeof(sa));
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        hOut = CreateFileA(out_path, GENERIC_WRITE, FILE_SHARE_READ, &sa,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        hErr = CreateFileA(err_path, GENERIC_WRITE, FILE_SHARE_READ, &sa,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        hNul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hOut == INVALID_HANDLE_VALUE || hErr == INVALID_HANDLE_VALUE)
        {
            if (hOut != INVALID_HANDLE_VALUE) CloseHandle(hOut);
            if (hErr != INVALID_HANDLE_VALUE) CloseHandle(hErr);
            if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
            if (reason && reason_cap) snprintf(reason, reason_cap, "could not create temp files");
            return NULL;
        }
        memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hOut;
        si.hStdError = hErr;
        si.hStdInput = (hNul != INVALID_HANDLE_VALUE) ? hNul : GetStdHandle(STD_INPUT_HANDLE);
        memset(&pi, 0, sizeof(pi));
        {
            char *cmd = g_strdup(cmdline);
            BOOL ok = cmd ? CreateProcessA(NULL, cmd, NULL, NULL, TRUE,
                                           CREATE_NO_WINDOW, NULL, NULL, &si, &pi) : FALSE;
            free(cmd);
            if (!ok)
            {
                CloseHandle(hOut);
                CloseHandle(hErr);
                if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
                remove(out_path);
                remove(err_path);
                if (reason && reason_cap)
                    snprintf(reason, reason_cap, "could not start helper (%lu)",
                             (unsigned long)GetLastError());
                return NULL;
            }
        }
        wr = WaitForSingleObject(pi.hProcess, (DWORD)timeout_ms);
        if (wr == WAIT_TIMEOUT)
        {
            timed_out = 1;
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        if (!GetExitCodeProcess(pi.hProcess, &code)) code = 1;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(hOut);
        CloseHandle(hErr);
        if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
        if (timed_out)
        {
            if (reason && reason_cap)
                snprintf(reason, reason_cap, "document helper timed out after %d s",
                         timeout_ms / 1000);
            remove(out_path);
            remove(err_path);
            return NULL;
        }
        if (code != 0)
        {
            char *err = g_read_file(err_path, NULL);
            if (reason && reason_cap)
            {
                if (err)
                {
                    g_trim_reason(err);
                    snprintf(reason, reason_cap, "%s",
                             err[0] ? err : "document helper failed");
                }
                else
                    snprintf(reason, reason_cap, "document helper failed (exit %lu)",
                             (unsigned long)code);
            }
            free(err);
            remove(out_path);
            remove(err_path);
            return NULL;
        }
        text = g_read_file(out_path, NULL);
        if (text && !text[0])
        {
            char *err = g_read_file(err_path, NULL);
            free(text);
            text = NULL;
            if (reason && reason_cap)
            {
                if (err) { g_trim_reason(err); }
                snprintf(reason, reason_cap, "%s",
                         (err && err[0]) ? err : "no extractable text");
            }
            free(err);
            remove(out_path);
            remove(err_path);
            return NULL;
        }
        remove(out_path);
        remove(err_path);
        return text;
    }
#else
    (void)timeout_ms;
    if (reason && reason_cap) snprintf(reason, reason_cap, "helper not supported on this platform");
    return NULL;
#endif
}

static char *g_load_document_file(const char *path, const char *exe_dir,
                                  int *is_doc_out, char *reason, size_t reason_cap)
{
    int ext_text = g_is_text_doc_name(path);
    int ext_external = g_is_external_doc_name(path);
    int ext_none = g_is_extensionless_name(path);
    if (is_doc_out) *is_doc_out = 1;
    if (reason && reason_cap) reason[0] = 0;
    if (ext_external)
    {
        char helper[1600], python[1024];
        if (!g_find_doc_helper(exe_dir, helper, sizeof(helper)))
        {
            if (reason && reason_cap) snprintf(reason, reason_cap, "document helper missing");
            return NULL;
        }
        if (!g_find_python(python, sizeof(python)))
        {
            if (reason && reason_cap) snprintf(reason, reason_cap, "Python runtime missing");
            return NULL;
        }
        return g_run_doc_helper(helper, python, path, reason, reason_cap);
    }
    if (ext_text || ext_none)
    {
        size_t l = 0;
        char *raw = g_read_file(path, &l);
        char *text;
        if (!raw)
        {
            if (reason && reason_cap) snprintf(reason, reason_cap, "could not read file");
            return NULL;
        }
        if (l >= 8 * 1024 * 1024)
        {
            free(raw);
            if (reason && reason_cap) snprintf(reason, reason_cap, "document too large (>8 MB)");
            return NULL;
        }
        if (ext_none)
        {
            size_t j;
            int has_nul = 0, printable = 0;
            for (j = 0; j < l && j < 4096; j++)
            {
                unsigned char c = (unsigned char)raw[j];
                if (c == 0) has_nul = 1;
                if (isprint(c) || c == '\n' || c == '\r' || c == '\t' || c >= 0x80)
                    printable++;
            }
            if (l > 0 && (has_nul || printable * 4 < (int)(j > 0 ? j : 1) * 3))
            {
                free(raw);
                if (is_doc_out) *is_doc_out = 0;
                return NULL;
            }
        }
        text = g_decode_text((const unsigned char *)raw, l);
        free(raw);
        return text;
    }
    if (reason && reason_cap) snprintf(reason, reason_cap, "unsupported document type");
    return NULL;
}

static void g_scan_dir_rec(const char *abs_dir, const char *rel_dir, const char *prefix,
                           int data_idx, g_scan_ctx *ctx)
{
    char path[2400];
    char inner_rel[1400];
    const char *name;
    DIR *dp;
    struct dirent *de;

    dp = opendir(abs_dir);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL)
    {
        g_stat_t st;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        g_join(path, sizeof(path), abs_dir, de->d_name);
        if (g_stat(path, &st) != 0)
            continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
        {
            if (g_ci_equal(de->d_name, "logs") || g_ci_equal(de->d_name, ".git"))
                continue;
#ifndef _WIN32
            {
                /* g_stat follows links: a symlinked folder could loop back on itself */
                struct stat lst;
                if (lstat(path, &lst) == 0 && S_ISLNK(lst.st_mode))
                    continue;
            }
#endif
            g_join(inner_rel, sizeof(inner_rel), rel_dir, de->d_name);
            g_scan_dir_rec(path, inner_rel, prefix, data_idx, ctx);
            continue;
        }
        if (st.st_mtime > *ctx->mtime)
            *ctx->mtime = st.st_mtime;
        name = de->d_name;
        g_join(inner_rel, sizeof(inner_rel), rel_dir, name);
        {
            char display[2000];
            snprintf(display, sizeof(display), "%s/%s", prefix, inner_rel);
            if (g_is_doc_name(name))
            {
                char reason[256] = "";
                int is_doc = 1;
                char *text = g_load_document_file(path, ctx->exe_dir, &is_doc,
                                                  reason, sizeof(reason));
                if (text)
                {
                    const char *lang = g_detect_lang(text);
                    g_doc_list_add(ctx->docs, display, text, lang, data_idx, 0,
                                   (int)st.st_size);
                }
                else if (is_doc && reason[0])
                {
                    g_doc_list_add(ctx->docs, display, NULL, "en", data_idx, 0,
                                   (int)st.st_size);
                    if (ctx->docs->count > 0)
                        snprintf(ctx->docs->items[ctx->docs->count - 1].error,
                                 sizeof(ctx->docs->items[ctx->docs->count - 1].error),
                                 "%s", reason);
                }
            }
            else if (g_is_image_name(name))
            {
                g_img_list_add(ctx->images, display, path, inner_rel, 0, data_idx);
            }
        }
    }
    closedir(dp);
}

/* ======================================================================== */
/* Model / pak extraction                                                   */
/* ======================================================================== */

static int g_is_player_model(const char *text)
{
    const char *p = text;
    while (p && *p)
    {
        char line[512], *w[4];
        int n = 0;
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char *q, *save = NULL, *tok;
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = 0;
        p = nl ? nl + 1 : NULL;
        q = strchr(line, '#');
        if (q) *q = 0;
        for (tok = strtok_r(line, " \t\r\n", &save); tok && n < 4;
             tok = strtok_r(NULL, " \t\r\n", &save))
            w[n++] = tok;
        if (n >= 2 && g_ci_equal(w[0], "type") && g_ci_equal(w[1], "player"))
            return 1;
    }
    return 0;
}

/* 1 if a '/'-separated path has a ".." component (models.txt must not escape the pak or folder) */
static int g_path_has_dotdot(const char *s)
{
    const char *p;
    for (p = s; *p; p++)
        if (p[0] == '.' && p[1] == '.' && (p == s || p[-1] == '/') && (p[2] == '/' || p[2] == 0))
            return 1;
    return 0;
}

static void g_parse_model_lines(gi_info *info, gi_character *ch, const char *model_text,
                                const char *model_path, const char *alias)
{
    const char *p = model_text;
    (void)alias;
    while (p && *p)
    {
        char line[2048];
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char *q, *save = NULL, *tok;
        char *toks[32];
        int n = 0, i;
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = 0;
        p = nl ? nl + 1 : NULL;
        q = strchr(line, '#');
        if (q) *q = 0;
        g_trim_inplace(line);
        if (!line[0]) continue;
        if (!strncasecmp(line, "name", 4) && isspace((unsigned char)line[4]))
        {
            if (!ch->name[0])
            {
                char *rest = line + 4;
                while (*rest && isspace((unsigned char)*rest)) rest++;
                {
                    size_t rl = strlen(rest);
                    while (rl > 0 && isspace((unsigned char)rest[rl - 1])) rest[--rl] = 0;
                    if (rest[0] == '"' && rl >= 2 && rest[rl - 1] == '"')
                    {
                        rest[rl - 1] = 0;
                        rest++;
                    }
                    g_utf8_copy(ch->name, sizeof(ch->name), rest, sizeof(ch->name) - 1);
                }
            }
            continue;
        }
        for (tok = strtok_r(line, " \t\r\n", &save); tok && n < 32;
             tok = strtok_r(NULL, " \t\r\n", &save))
            toks[n++] = tok;
        if (n == 0) continue;
        if (g_ci_equal(toks[0], "com") && n >= 3)
        {
            char input_raw[512];
            char canon[128], disp[128], label[192], id[64];
            const char *target;
            size_t used = 0;
            int dup = 0, j;
            input_raw[0] = 0;
            for (i = 1; i < n - 1; i++)
            {
                if (!strcmp(toks[i], "->"))
                    continue;
                if (used + strlen(toks[i]) + 2 >= sizeof(input_raw))
                    break;
                if (used) input_raw[used++] = ' ';
                used += (size_t)snprintf(input_raw + used, sizeof(input_raw) - used, "%s", toks[i]);
            }
            target = toks[n - 1];
            if (!target[0]) continue;
            if (!(g_ends_with_ci(target, "freespecial") ||
                  (strlen(target) > 11 && !strncasecmp(target, "freespecial", 11)) ||
                  !strncasecmp(target, "special", 7)))
                continue;
            if (!mi_normalize_input(input_raw, canon, sizeof(canon)))
                continue;
            for (j = 0; j < ch->move_count; j++)
            {
                if (!strcmp(ch->moves[j].input, canon) &&
                    (!strncasecmp(ch->moves[j].id, target, strlen(target)) &&
                     (ch->moves[j].id[strlen(target)] == 0 || ch->moves[j].id[strlen(target)] == '-')))
                {
                    dup = 1;
                    break;
                }
            }
            if (dup) continue;
            snprintf(id, sizeof(id), "%s", target);
            for (i = 0; i < (int)strlen(id); i++)
                id[i] = (char)tolower((unsigned char)id[i]);
            {
                int existing = 0;
                for (j = 0; j < ch->move_count; j++)
                {
                    size_t tl = strlen(id);
                    if (!strncasecmp(ch->moves[j].id, id, tl) &&
                        (ch->moves[j].id[tl] == 0 || ch->moves[j].id[tl] == '-'))
                        existing++;
                }
                if (existing > 0)
                {
                    char base[64];
                    snprintf(base, sizeof(base), "%s", id);
                    snprintf(id, sizeof(id), "%s-%d", base, existing + 1);
                }
            }
            mi_input_display(canon, disp, sizeof(disp));
            mi_auto_label(target, disp, label, sizeof(label));
            {
                gi_move *m = g_char_add_move(ch);
                snprintf(m->id, sizeof(m->id), "%s", id);
                m->has_name = 0;
                m->name[0] = 0;
                g_utf8_copy(m->auto_label, sizeof(m->auto_label), label, sizeof(m->auto_label) - 1);
                g_utf8_copy(m->input, sizeof(m->input), canon, sizeof(m->input) - 1);
                g_utf8_copy(m->input_display, sizeof(m->input_display), disp,
                            sizeof(m->input_display) - 1);
                snprintf(m->source, sizeof(m->source), "pak");
                g_utf8_copy(m->source_file, sizeof(m->source_file), model_path,
                            sizeof(m->source_file) - 1);
                m->confidence = 1.0;
                m->needs_check = 0;
            }
            (void)info;
        }
    }
}

static gi_character *g_info_add_char_into(gi_info *info)
{
    gi_character *n = (gi_character *)realloc(info->characters,
                                              (size_t)(info->char_count + 1) * sizeof(*n));
    if (!n) return NULL;
    info->characters = n;
    memset(&info->characters[info->char_count], 0, sizeof(info->characters[0]));
    return &info->characters[info->char_count++];
}

static int g_extract_pak_characters(g_source *src, gi_info *info, char *err, size_t err_cap)
{
    unsigned char *data = NULL;
    size_t len = 0;
    char *models;
    const char *p;

    if (!g_source_read(src, "data/models.txt", &data, &len))
    {
        if (err) snprintf(err, err_cap, "data/models.txt not found");
        return 0;
    }
    models = g_decode_text(data, len);
    free(data);
    if (!models)
    {
        if (err) snprintf(err, err_cap, "out of memory reading models.txt");
        return 0;
    }
    p = models;
    while (p && *p)
    {
        char line[2048];
        const char *nl = strchr(p, '\n');
        size_t ll = nl ? (size_t)(nl - p) : strlen(p);
        char *q, *save = NULL, *tok;
        char *w[6];
        int n = 0;
        if (ll >= sizeof(line)) ll = sizeof(line) - 1;
        memcpy(line, p, ll);
        line[ll] = 0;
        p = nl ? nl + 1 : NULL;
        q = strchr(line, '#');
        if (q) *q = 0;
        for (tok = strtok_r(line, " \t\r\n", &save); tok && n < 6;
             tok = strtok_r(NULL, " \t\r\n", &save))
            w[n++] = tok;
        if (n >= 3 && (g_ci_equal(w[0], "load") || g_ci_equal(w[0], "know")))
        {
            char rel[1024], alias[128];
            unsigned char *mdata = NULL;
            size_t mlen = 0;
            char *mtext;
            snprintf(alias, sizeof(alias), "%s", w[1]);
            snprintf(rel, sizeof(rel), "%s", w[2]);
            g_lower_slash(rel);
            if (strncmp(rel, "data/", 5) != 0)
            {
                char tmp[1024];
                snprintf(tmp, sizeof(tmp), "data/%s", rel);
                snprintf(rel, sizeof(rel), "%s", tmp);
            }
            if (g_path_has_dotdot(rel) || !g_source_read(src, rel, &mdata, &mlen))
                continue;
            mtext = g_decode_text(mdata, mlen);
            free(mdata);
            if (!mtext) continue;
            if (g_is_player_model(mtext))
            {
                gi_character ch;
                char id[128];
                memset(&ch, 0, sizeof(ch));
                gi_slugify(alias, id, sizeof(id));
                if (!id[0])
                    snprintf(id, sizeof(id), "char%d", info->char_count + 1);
                snprintf(ch.id, sizeof(ch.id), "%s", id);
                ch.name[0] = 0;
                g_utf8_copy(ch.model_path, sizeof(ch.model_path), rel, sizeof(ch.model_path) - 1);
                g_parse_model_lines(info, &ch, mtext, rel, alias);
                if (!ch.name[0])
                    snprintf(ch.name, sizeof(ch.name), "%s", alias);
                {
                    gi_character *nc = g_info_add_char_into(info);
                    if (nc)
                        *nc = ch;
                }
            }
            free(mtext);
        }
    }
    free(models);
    return 1;
}


/* ======================================================================== */
/* Input notation parsing (documents / OCR)                                 */
/* ======================================================================== */

static void g_norm_arrows(const char *src, char *dst, size_t cap)
{
    size_t u = 0;
    const unsigned char *p = (const unsigned char *)(src ? src : "");
    while (*p && u + 6 < cap)
    {
        if (p[0] == 0xE2 && p[1] == 0x86 && p[2] >= 0x90 && p[2] <= 0x99)
        {
            const char *rep = " ";
            switch (p[2])
            {
            case 0x90: rep = " B "; break;
            case 0x91: rep = " U "; break;
            case 0x92: rep = " F "; break;
            case 0x93: rep = " D "; break;
            default: rep = " "; break;
            }
            u += (size_t)snprintf(dst + u, cap - u, "%s", rep);
            p += 3;
            continue;
        }
        if (p[0] == '-' && p[1] == '>')
        {
            u += (size_t)snprintf(dst + u, cap - u, " F ");
            p += 2;
            continue;
        }
        if (p[0] == '<' && p[1] == '-')
        {
            u += (size_t)snprintf(dst + u, cap - u, " B ");
            p += 2;
            continue;
        }
        if (*p == '\r' || *p == '\n' || *p == '\t')
            dst[u++] = ' ';
        else
            dst[u++] = (char)*p;
        p++;
    }
    dst[u] = 0;
}

static void g_ascii_lower(const char *in, char *out, size_t cap)
{
    size_t i;
    if (!out || cap == 0) return;
    for (i = 0; in && in[i] && i + 1 < cap; i++)
    {
        unsigned char c = (unsigned char)in[i];
        out[i] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    }
    out[i] = 0;
}

static int g_is_button_step_part(const char *part)
{
    return !strcmp(part, "A") || !strcmp(part, "A2") || !strcmp(part, "A3") ||
           !strcmp(part, "A4") || !strcmp(part, "J") || !strcmp(part, "S") ||
           !strcmp(part, "START");
}

static int g_canon_has_direction(const char *canon)
{
    char buf[256], *tok, *save = NULL;
    snprintf(buf, sizeof(buf), "%s", canon);
    for (tok = strtok_r(buf, " ", &save); tok; tok = strtok_r(NULL, " ", &save))
    {
        char part[64], *p, *ps = NULL;
        snprintf(part, sizeof(part), "%s", tok);
        for (p = strtok_r(part, "+", &ps); p; p = strtok_r(NULL, "+", &ps))
            if (!strcmp(p, "U") || !strcmp(p, "D") || !strcmp(p, "F") ||
                !strcmp(p, "B") || !strcmp(p, "L") || !strcmp(p, "R") ||
                !strcmp(p, "UF") || !strcmp(p, "UB") || !strcmp(p, "DF") ||
                !strcmp(p, "DB") || !strcmp(p, "UL") || !strcmp(p, "UR") ||
                !strcmp(p, "DL") || !strcmp(p, "DR"))
                return 1;
    }
    return 0;
}

static int g_canon_step_count(const char *canon)
{
    int n = 0;
    const char *p = canon;
    while (p && *p)
    {
        while (*p && *p == ' ') p++;
        if (!*p) break;
        n++;
        while (*p && *p != ' ') p++;
    }
    return n;
}

/* Matching key: '+' chords are split into sequence steps so documented
 * "QCF+A" and engine `com d f a` compare equal. */
static void g_match_key(const char *input, char *out, size_t cap)
{
    size_t u = 0;
    int pending_space = 0;
    const char *p = input;
    if (!out || cap == 0) return;
    out[0] = 0;
    while (p && *p && u + 2 < cap)
    {
        char c = *p++;
        if (c == '+' || isspace((unsigned char)c) || c == ',')
        {
            pending_space = u > 0;
            continue;
        }
        if (pending_space && u > 0 && u + 1 < cap)
            out[u++] = ' ';
        pending_space = 0;
        out[u++] = (char)toupper((unsigned char)c);
    }
    out[u] = 0;
}

static void g_emit_canon_step(char steps[][64], int *nsteps, const char *canon, int join)
{
    if (!canon || !canon[0] || *nsteps >= 32)
        return;
    if (join && *nsteps > 0)
    {
        size_t l = strlen(steps[*nsteps - 1]);
        if (l + strlen(canon) + 2 < 64)
        {
            steps[*nsteps - 1][l++] = '+';
            snprintf(steps[*nsteps - 1] + l, 64 - l, "%s", canon);
            return;
        }
    }
    snprintf(steps[*nsteps], 64, "%s", canon);
    (*nsteps)++;
}

static int g_emit_motion(const char *motion, char steps[][64], int *nsteps, int join)
{
    char buf[64], *tok, *save = NULL;
    int first = 1;
    snprintf(buf, sizeof(buf), "%s", motion);
    for (tok = strtok_r(buf, " ", &save); tok; tok = strtok_r(NULL, " ", &save))
    {
        g_emit_canon_step(steps, nsteps, tok, join && first);
        first = 0;
    }
    return 1;
}

typedef struct { const char *word; const char *token; } g_kw;

static const g_kw g_multilingual_kw[] = {
    { "abajo", "D" }, { "baixo", "D" }, { "basso", "D" }, { "bas", "D" }, { "unten", "D" }, { "runter", "D" },
    { "\xCE\xBA\xCE\xAC\xCF\x84\xCF\x89", "D" }, { "\xE4\xB8\x8B", "D" },
    { "arriba", "U" }, { "cima", "U" }, { "alto", "U" }, { "haut", "U" }, { "oben", "U" }, { "hoch", "U" },
    { "\xCF\x80\xCE\xAC\xCE\xBD\xCF\x89", "U" }, { "\xE4\xB8\x8A", "U" },
    { "adelante", "F" }, { "frente", "F" }, { "avanti", "F" }, { "avant", "F" }, { "vor", "F" },
    { "vorw\xC3\xA4rts", "F" }, { "vorwaerts", "F" }, { "\xCE\xBC\xCF\x80\xCF\x81\xCE\xBF\xCF\x83\xCF\x84\xCE\xAC", "F" },
    { "\xE5\x89\x8D", "F" },
    { "atras", "B" }, { "atr\xC3\xA1s", "B" }, { "tras", "B" }, { "indietro", "B" },
    { "arri\xC3\xA8" "re", "B" }, { "arriere", "B" }, { "zur\xC3\xBC" "ck", "B" }, { "zurueck", "B" },
    { "r\xC3\xBC" "ckw\xC3\xA4rts", "B" }, { "rueckwaerts", "B" }, { "\xCF\x80\xCE\xAF\xCF\x83\xCF\x89", "B" },
    { "\xE5\xBE\x8C", "B" }, { "\xE5\x90\x8E", "B" },
    { "izquierda", "L" }, { "esquerda", "L" }, { "sinistra", "L" }, { "gauche", "L" }, { "links", "L" },
    { "\xCE\xB1\xCF\x81\xCE\xB9\xCF\x83\xCF\x84\xCE\xB5\xCF\x81\xCE\xAC", "L" }, { "\xE5\xB7\xA6", "L" },
    { "derecha", "R" }, { "direita", "R" }, { "destra", "R" }, { "droite", "R" }, { "rechts", "R" },
    { "\xCE\xB4\xCE\xB5\xCE\xBE\xCE\xB9\xCE\xAC", "R" }, { "\xE5\x8F\xB3", "R" },
    { "atacar", "A" }, { "ataque", "A" }, { "golpe", "A" }, { "pu\xC3\xB1o", "A" }, { "puno", "A" },
    { "soco", "A" }, { "pugno", "A" }, { "colpo", "A" }, { "poing", "A" }, { "frappe", "A" },
    { "coup", "A" }, { "angriff", "A" }, { "faust", "A" }, { "schlag", "A" },
    { "\xCE\xB5\xCF\x80\xCE\xAF\xCE\xB8\xCE\xB5\xCF\x83\xCE\xB7", "A" }, { "\xCE\xB3\xCF\x81\xCE\xBF\xCE\xB8\xCE\xB9\xCE\xAC", "A" },
    { "\xE3\x83\x91\xE3\x83\xB3\xE3\x83\x81", "A" }, { "\xE6\x94\xBB\xE6\x92\x83", "A" },
    { "patada", "A2" }, { "chute", "A2" }, { "coice", "A2" }, { "calcio", "A2" }, { "pied", "A2" },
    { "tritt", "A2" }, { "\xCE\xBA\xCE\xBB\xCF\x8E\xCF\x84\xCF\x83\xCE\xB7\xCE\xBC\xCE\xB1", "A2" },
    { "\xE3\x82\xAD\xE3\x83\x83\xE3\x82\xAF", "A2" },
    { "saltar", "J" }, { "salto", "J" }, { "saltare", "J" }, { "saut", "J" }, { "sauter", "J" },
    { "sprung", "J" }, { "springen", "J" }, { "\xCE\xAC\xCE\xBB\xCE\xBC\xCE\xB1", "J" },
    { "\xCF\x80\xCE\xAE\xCE\xB4\xCE\xB7\xCE\xBC\xCE\xB1", "J" }, { "\xE3\x82\xB8\xE3\x83\xA3\xE3\x83\xB3\xE3\x83\x97", "J" },
    { "especial", "S" }, { "speciale", "S" }, { "sp\xC3\xA9" "cial", "S" }, { "special", "S" },
    { "spezial", "S" }, { "\xCE\xB5\xCE\xB9\xCE\xB4\xCE\xB9\xCE\xBA\xCF\x8C", "S" },
    { "\xE3\x82\xB9\xE3\x83\x9A\xE3\x82\xB7\xE3\x83\xA3\xE3\x83\xAB", "S" },
    { "bloquear", "S" }, { "bloqueo", "S" }, { "defender", "S" }, { "guardia", "S" }, { "parare", "S" },
    { "bloquer", "S" }, { "garde", "S" }, { "blocken", "S" }, { "block", "S" }, { "guard", "S" },
    { "defend", "S" }, { "\xCE\xAC\xCE\xBC\xCF\x85\xCE\xBD\xCE\xB1", "S" }, { "\xE3\x82\xAC\xE3\x83\xBC\xE3\x83\x89", "S" }
};

static const char *g_lookup_kw(const char *low, const char *orig)
{
    size_t i;
    for (i = 0; i < sizeof(g_multilingual_kw) / sizeof(g_multilingual_kw[0]); i++)
    {
        if (!strcmp(low, g_multilingual_kw[i].word) ||
            !strcmp(orig, g_multilingual_kw[i].word))
            return g_multilingual_kw[i].token;
    }
    return NULL;
}

static const char *g_action_to_token(const char *action)
{
    char low[256];
    g_ascii_lower(action ? action : "", low, sizeof(low));
    if (strstr(low, "attack4") || strstr(low, "attack 4")) return "A4";
    if (strstr(low, "attack3") || strstr(low, "attack 3")) return "A3";
    if (strstr(low, "attack2") || strstr(low, "attack 2") || strstr(low, "kick") ||
        strstr(low, "patada") || strstr(low, "calcio") || strstr(low, "chute") ||
        strstr(low, "coice") || strstr(low, "tritt"))
        return "A2";
    if (strstr(low, "jump") || strstr(low, "salt") || strstr(low, "saut") ||
        strstr(low, "sprung") || strstr(low, "spring") || strstr(low, "\xCE\xAC\xCE\xBB\xCE\xBC") ||
        strstr(low, "\xE3\x82\xB8\xE3\x83\xA3"))
        return "J";
    if (strstr(low, "special") || strstr(low, "especial") || strstr(low, "speciale") ||
        strstr(low, "sp\xC3\xA9" "cial") || strstr(low, "spezial") || strstr(low, "power") ||
        strstr(low, "block") || strstr(low, "guard") || strstr(low, "defend") ||
        strstr(low, "\xCE\xB5\xCE\xB9\xCE\xB4\xCE\xB9\xCE\xBA"))
        return "S";
    if (strstr(low, "attack") || strstr(low, "punch") || strstr(low, "atac") ||
        strstr(low, "ataque") || strstr(low, "golpe") || strstr(low, "pugno") ||
        strstr(low, "poing") || strstr(low, "angriff") || strstr(low, "faust") ||
        strstr(low, "\xCE\xB5\xCF\x80\xCE\xAF\xCE\xB8") || strstr(low, "\xE6\x94\xBB\xE6\x92\x83"))
        return "A";
    return NULL;
}

static int g_notation_token(const char *tok, const gi_info *info, char steps[][64],
                            int *nsteps, int pending_plus)
{
    char low[128], canon[64];
    const char *kw;
    int i;

    g_ascii_lower(tok, low, sizeof(low));
    if (!low[0]) return 1;

    if (!strcmp(low, "qcf")) return g_emit_motion("D F", steps, nsteps, pending_plus);
    if (!strcmp(low, "qcb")) return g_emit_motion("D B", steps, nsteps, pending_plus);
    if (!strcmp(low, "hcf")) return g_emit_motion("B D F", steps, nsteps, pending_plus);
    if (!strcmp(low, "hcb")) return g_emit_motion("F D B", steps, nsteps, pending_plus);
    if (!strcmp(low, "dp")) return g_emit_motion("F D F", steps, nsteps, pending_plus);
    if (!strcmp(low, "rdp")) return g_emit_motion("B D B", steps, nsteps, pending_plus);
    if (!strcmp(low, "360")) return g_emit_motion("F D B U F", steps, nsteps, pending_plus);
    if (!strcmp(low, "720")) return g_emit_motion("F D B U F D B U F", steps, nsteps, pending_plus);

    {
        int all_digits = 1;
        for (i = 0; low[i]; i++)
            if (!isdigit((unsigned char)low[i])) { all_digits = 0; break; }
        if (all_digits && low[0])
        {
            if (!strcmp(low, "623")) return g_emit_motion("F D F", steps, nsteps, pending_plus);
            if (!strcmp(low, "421")) return g_emit_motion("B D B", steps, nsteps, pending_plus);
            {
                int first = 1;
                for (i = 0; low[i]; i++)
                {
                    const char *dt = NULL;
                    switch (low[i])
                    {
                    case '1': dt = "DB"; break;
                    case '2': dt = "D"; break;
                    case '3': dt = "DF"; break;
                    case '4': dt = "B"; break;
                    case '5': dt = NULL; break;
                    case '6': dt = "F"; break;
                    case '7': dt = "UB"; break;
                    case '8': dt = "U"; break;
                    case '9': dt = "UF"; break;
                    default: dt = NULL; break;
                    }
                    if (dt)
                    {
                        g_emit_canon_step(steps, nsteps, dt, pending_plus && first);
                        first = 0;
                    }
                }
                return 1;
            }
        }
    }

    kw = g_lookup_kw(low, tok);
    if (kw)
        return g_emit_motion(kw, steps, nsteps, pending_plus);

    if (mi_step_canonical(low, canon, sizeof(canon)))
    {
        if (!strcmp(canon, "-"))
            return 1;
        return g_emit_motion(canon, steps, nsteps, pending_plus);
    }

    if (info)
    {
        for (i = 0; i < info->control_count; i++)
        {
            if (g_ci_equal(info->controls[i].button, low))
            {
                const char *at = g_action_to_token(info->controls[i].action);
                if (at)
                    return g_emit_motion(at, steps, nsteps, pending_plus);
            }
        }
    }
    return 0;
}

static int g_parse_input_notation(const char *raw, const gi_info *info,
                                  char *out, size_t out_cap, int *step_out)
{
    char norm[2048], tok[128], steps[32][64], clean[32][64];
    int nsteps = 0, nclean = 0, pending_plus = 0;
    size_t ti = 0, i, len;
    int has_button = 0;

    if (out && out_cap) out[0] = 0;
    if (step_out) *step_out = 0;
    if (!raw || !raw[0]) return 0;
    g_norm_arrows(raw, norm, sizeof(norm));
    len = strlen(norm);
    tok[0] = 0;
    for (i = 0; i <= len; i++)
    {
        char c = i < len ? norm[i] : ' ';
        if (c == '+')
        {
            if (ti > 0)
            {
                tok[ti] = 0;
                if (!g_notation_token(tok, info, steps, &nsteps, pending_plus))
                    return 0;
                ti = 0;
            }
            pending_plus = 1;
            continue;
        }
        if (i == len || c == ' ' || c == ',' || c == ';' || c == '|' ||
            c == '(' || c == ')' || c == '[' || c == ']' || c == '{' ||
            c == '}' || c == ':' || c == '=' || c == '/' || c == '&' ||
            c == '.' || c == '"' || c == '\'' || c == '\t' || c == '\r' ||
            c == '\n')
        {
            if (ti > 0)
            {
                tok[ti] = 0;
                if (!g_notation_token(tok, info, steps, &nsteps, pending_plus))
                    return 0;
                ti = 0;
                pending_plus = 0;
            }
            continue;
        }
        if (ti + 1 < sizeof(tok))
            tok[ti++] = c;
    }
    for (i = 0; i < (size_t)nsteps; i++)
    {
        char part[64], *p, *save = NULL;
        char joined[64];
        size_t ju = 0;
        int any = 0;
        snprintf(part, sizeof(part), "%s", steps[i]);
        joined[0] = 0;
        for (p = strtok_r(part, "+", &save); p; p = strtok_r(NULL, "+", &save))
        {
            if (!strcmp(p, "DF") || !strcmp(p, "DB") || !strcmp(p, "UF") ||
                !strcmp(p, "UB"))
                continue;
            if (!strcmp(p, "-") || !p[0])
                continue;
            if (ju + strlen(p) + 2 >= sizeof(joined)) break;
            if (ju) joined[ju++] = '+';
            ju += (size_t)snprintf(joined + ju, sizeof(joined) - ju, "%s", p);
            any = 1;
        }
        if (!any) continue;
        snprintf(clean[nclean], 64, "%s", joined);
        nclean++;
    }
    if (nclean <= 0) return 0;
    {
        size_t used = 0;
        for (i = 0; i < (size_t)nclean; i++)
        {
            char part[64], *p, *save = NULL;
            snprintf(part, sizeof(part), "%s", clean[i]);
            for (p = strtok_r(part, "+", &save); p; p = strtok_r(NULL, "+", &save))
                if (g_is_button_step_part(p)) has_button = 1;
            if (used + strlen(clean[i]) + 2 >= out_cap) break;
            if (used) out[used++] = ' ';
            used += (size_t)snprintf(out + used, out_cap - used, "%s", clean[i]);
        }
        if (step_out) *step_out = nclean;
    }
    return has_button && out[0] != 0;
}

static int g_parse_input_prefix(const char *raw, const gi_info *info,
                                 char *out, size_t out_cap)
{
    char buf[1024];
    int cut, iter;
    if (!raw || !raw[0]) return 0;
    snprintf(buf, sizeof(buf), "%s", raw);
    cut = (int)strlen(buf);
    for (iter = 0; iter < 48 && cut > 0; iter++)
    {
        while (cut > 0 && (isspace((unsigned char)buf[cut - 1]) || buf[cut - 1] == ',' ||
                           buf[cut - 1] == ';' || buf[cut - 1] == '|' ||
                           buf[cut - 1] == '.' || buf[cut - 1] == ')'))
            buf[--cut] = 0;
        if (cut <= 0) break;
        if (g_parse_input_notation(buf, info, out, out_cap, NULL))
            return 1;
        cut--;
        while (cut > 0 && !strchr(" \t,;|:()[]{}", buf[cut])) cut--;
        if (cut <= 0) break;
        buf[cut] = 0;
    }
    return 0;
}

static int g_input_well_ordered(const char *canon)
{
    char buf[256], *tok, *save = NULL;
    int seen_btn = 0;
    snprintf(buf, sizeof(buf), "%s", canon);
    for (tok = strtok_r(buf, " ", &save); tok; tok = strtok_r(NULL, " ", &save))
    {
        int has_btn = 0, has_dir = 0;
        char part[64], *p, *ps = NULL;
        snprintf(part, sizeof(part), "%s", tok);
        for (p = strtok_r(part, "+", &ps); p; p = strtok_r(NULL, "+", &ps))
        {
            if (g_is_button_step_part(p)) has_btn = 1;
            else has_dir = 1;
        }
        if (seen_btn && has_dir) return 0;
        if (has_btn) seen_btn = 1;
    }
    return 1;
}

/* Split a line into a leading name and a trailing documented input sequence.
 * allow_empty_prefix=1 accepts the whole text as input; otherwise a
 * non-empty name prefix is required. Returns 1 and fills prefix/canon/display. */
static int g_split_trailing_input(const char *text, const gi_info *info, int allow_empty_prefix,
                                  char *prefix, size_t pcap, char *canon, size_t ccap,
                                  char *disp, size_t dcap)
{
    char norm[2048];
    char fb_prefix[1024] = "", fb_canon[192] = "", fb_disp[192] = "";
    int have_fb = 0;
    size_t len, pos;
    if (prefix && pcap) prefix[0] = 0;
    if (canon && ccap) canon[0] = 0;
    if (disp && dcap) disp[0] = 0;
    if (!text || !text[0]) return 0;
    g_norm_arrows(text, norm, sizeof(norm));
    len = strlen(norm);
    for (pos = 0; pos < len; pos++)
    {
        char cbuf[192];
        int steps = 0, ok;
        if (pos > 0)
        {
            unsigned char prev = (unsigned char)norm[pos - 1];
            if (!(isspace(prev) || prev == ',' || prev == ':' || prev == ')' ||
                  prev == '(' || prev == '/' || prev == '|'))
                continue;
        }
        if (pos == 0 && !allow_empty_prefix)
            continue;
        while (pos < len && isspace((unsigned char)norm[pos]))
            pos++;
        if (pos >= len) break;
        if (pos > 0)
        {
            char w[32];
            size_t wn = 0, wp = pos;
            while (wp < len && !isspace((unsigned char)norm[wp]) && wn + 1 < sizeof(w))
                w[wn++] = norm[wp++];
            w[wn] = 0;
            if (!strcasecmp(w, "special") || !strcasecmp(w, "attack") ||
                !strcasecmp(w, "jump") || !strcasecmp(w, "punch") ||
                !strcasecmp(w, "kick") || !strcasecmp(w, "guard") ||
                !strcasecmp(w, "block") || !strcasecmp(w, "button"))
                continue;
        }
        ok = g_parse_input_notation(norm + pos, info, cbuf, sizeof(cbuf), &steps);
        if (!ok) continue;
        {
            char pre[1024];
            size_t pl = pos;
            while (pl > 0 && (norm[pl - 1] == ' ' || norm[pl - 1] == '\t' ||
                              norm[pl - 1] == ',' || norm[pl - 1] == ':' ||
                              norm[pl - 1] == '-' || norm[pl - 1] == '/'))
                pl--;
            if (pl >= sizeof(pre)) pl = sizeof(pre) - 1;
            memcpy(pre, norm, pl);
            pre[pl] = 0;
            g_trim_inplace(pre);
            if (!g_input_well_ordered(cbuf))
            {
                if (!have_fb)
                {
                    snprintf(fb_prefix, sizeof(fb_prefix), "%s", pre);
                    snprintf(fb_canon, sizeof(fb_canon), "%s", cbuf);
                    if (disp) mi_input_display(cbuf, fb_disp, sizeof(fb_disp));
                    have_fb = 1;
                }
                if (!(pos == 0 && allow_empty_prefix))
                    continue;
            }
            if (prefix) g_utf8_copy(prefix, pcap, pre, pcap - 1);
            if (canon) snprintf(canon, ccap, "%s", cbuf);
            if (disp) mi_input_display(cbuf, disp, dcap);
            return 1;
        }
    }
    if (have_fb)
    {
        if (prefix) g_utf8_copy(prefix, pcap, fb_prefix, pcap - 1);
        if (canon) snprintf(canon, ccap, "%s", fb_canon);
        if (disp) snprintf(disp, dcap, "%s", fb_disp);
        return 1;
    }
    return 0;
}

static int g_is_generic_label(const char *s)
{
    char low[128];
    static const char *const generic[] = {
        "move", "special", "signature", "release", "super", "combo", "technique",
        "skill", "command", "attack", "grab", "throw", "dash", "counter", "other",
        "art", "secret", "hidden", "desperation", "ultimate", "hyper"
    };
    size_t i;
    g_ascii_lower(s, low, sizeof(low));
    g_trim_inplace(low);
    for (i = 0; i < sizeof(generic) / sizeof(generic[0]); i++)
    {
        size_t gl = strlen(generic[i]);
        if (!strncmp(low, generic[i], gl) &&
            (low[gl] == 0 || low[gl] == ' ' || low[gl] == ':' || low[gl] == '-' ||
             isdigit((unsigned char)low[gl])))
            return 1;
    }
    return 0;
}

static int g_word_count(const char *s)
{
    int n = 0, in = 0;
    for (; s && *s; s++)
    {
        if (isalnum((unsigned char)*s) || (unsigned char)*s >= 0x80)
        {
            if (!in) { n++; in = 1; }
        }
        else in = 0;
    }
    return n;
}

static int g_name_rejected(const char *name)
{
    char low[300], padded[320];
    static const char *const bad[] = {
        "press", "hold", "while", "when", "if", "use", "you", "your", "note",
        "tip", "then", "repeat", "perform", "or", "and", "the", "this", "that",
        "all characters", "more to be", "basically", "how to", "controls",
        "control", "moves", "move list", "movelist", "special moves",
        "basic moves", "grab and throw", "grab & throw", "character movelist",
        "version", "update", "changelog", "credits", "index", "tips", "combo",
        "combos", "story", "modes", "release attack", "warning",
        "attack", "special", "jump", "guard", "block", "run", "walk", "shoot",
        "punch", "kick", "button", "menu", "start", "select", "pause",
        "screenshot", "gameplay",
        "second hit", "on second", "breaks into", "unless", "its useful",
        "can also", "cannot", "not all", "this move", "check", "read the",
        "normal mode", "bucky mode", "flight commands", "power grids",
        "passive skills", "exclusive skills", "personal quote", "real name",
        "first appearance", "coder", "sprite rip", "sprite edits", "voices",
        "button layout", "general command list", "personal command list",
        "control options", "main menu", "press start", "game over",
        "strenght:", "strength:", "defense:", "life:", "power:", "speed:",
        "range:", "during", "after fall", "before ", "partner assist",
        "combo attack", "charge attack", "body protection", "weapon move",
        "non-knockdown", "nonknockdown", 
        "hero move", "boss introduction", "including"
    };
    static const char *const stat_words[] = {
        "power", "attack", "speed", "defense", "strenght", "strength",
        "energy", "lives", "life", "range"
    };
    size_t i;
    if (!name) return 1;
    g_ascii_lower(name, low, sizeof(low));
    g_trim_inplace(low);
    {
        char *p = low;
        while (*p && !isalnum((unsigned char)*p) && (unsigned char)*p < 0x80) p++;
        if (p != low) memmove(low, p, strlen(p) + 1);
    }
    if (strlen(low) < 2) return 1;
    if (strlen(low) > 64) return 1;
    if (g_word_count(low) > 8) return 1;
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
        size_t bl = strlen(bad[i]);
        if (!strncmp(low, bad[i], bl) &&
            (low[bl] == 0 || low[bl] == ' ' || low[bl] == ':' || low[bl] == '.' ||
             low[bl] == '!' || low[bl] == ',' || low[bl] == ';' || low[bl] == '-'))
            return 1;
    }
    {
        static const char *const exact_bad[] = {
            "power", "speed", "defense", "strength", "life", "lives", "energy",
            "power grids", "attack", "attack 1", "attack 2", "attack 3",
            "attack 4", "attack 5", "special", "jump", "block", "guard",
            "punch", "kick", "run", "walk", "shoot", "combo", "combo 1",
            "or", "and", "the", "yes", "no", "none", "jumping", "running", "walking", "standing", "ducking",
            "cursor map", "players", "player", "l1", "r1", "l2", "r2", "l3", "r3", "select", "start"
        };
        for (i = 0; i < sizeof(exact_bad) / sizeof(exact_bad[0]); i++)
            if (!strcmp(low, exact_bad[i])) return 1;
    }
    if (strchr(low, ':') || strchr(low, ',') || strpbrk(low, "<>={}[]"))
        return 1;
    snprintf(padded, sizeof(padded), " %s ", low);
    if (strstr(padded, " is ") || strstr(padded, " are ") || strstr(padded, " during ") ||
        strstr(padded, " when ") || strstr(padded, " while ") || strstr(padded, " then ") ||
        strstr(padded, " you ") || strstr(padded, " your ") || strstr(padded, " this ") ||
        strstr(padded, " that ") || strstr(padded, " will ") || strstr(padded, " can ") ||
        strstr(padded, " could ") || strstr(padded, " would ") || strstr(padded, " should ") ||
        strstr(padded, " may ") || strstr(padded, " must ") || strstr(padded, " should ") ||
        strstr(padded, " to perform ") || strstr(padded, " if ") ||
        strstr(padded, " performed ") || strstr(padded, " useful ") ||
        strstr(padded, " breaks ") || strstr(padded, " unless ") ||
        strstr(padded, " check ") || strstr(padded, " read ") ||
        strstr(padded, " from ") || strstr(padded, " away ") ||
        strstr(low, ". "))
        return 1;
    if (strchr(low, '!') || strchr(low, '?') || strchr(low, ';'))
        return 1;
    if (strstr(low, " - "))
        return 1;
    {
        char canon[192];
        if (g_parse_input_notation(name, NULL, canon, sizeof(canon), NULL))
            return 1;
    }
    if (!strchr(low, ' ') && strlen(low) <= 10)
    {
        for (i = 0; i < sizeof(stat_words) / sizeof(stat_words[0]); i++)
            if (g_levenshtein(low, stat_words[i]) <= 2)
                return 1;
    }
    if (!strncmp(low, "freespecial", 11) || !strncmp(low, "jumpattack", 10) ||
        !strncmp(low, "jump attack", 11) || !strncmp(low, "follow", 6) ||
        !strncmp(low, "attack ", 7) || !strncmp(low, "attackback", 10))
        return 1;
    if (strlen(low) == 1 && isalnum((unsigned char)low[0]))
        return 1;
    if (isalnum((unsigned char)low[0]) && low[1] == ':')
        return 1;
    return 0;
}

static int g_trim_parenthetical_followup(char *s)
{
    char *p;
    if ((p = strstr(s, " (+")) != NULL || (p = strstr(s, "(+")) != NULL)
    {
        if (p == s) return 0;
        *p = 0;
        return 1;
    }
    return 0;
}

static int g_line_looks_like_move(const char *line, const gi_info *info)
{
    char norm[2048], canon[192], disp[192], pre[1024];
    char *colon;
    if (!line) return 0;
    g_norm_arrows(line, norm, sizeof(norm));
    g_trim_inplace(norm);
    if (!norm[0]) return 0;
    if (!strncasecmp(norm, "press ", 6))
        return 1;
    colon = strchr(norm, ':');
    if (colon && colon[1])
        return g_split_trailing_input(colon + 1, info, 1, pre, sizeof(pre),
                                      canon, sizeof(canon), disp, sizeof(disp));
    return g_split_trailing_input(norm, info, 0, pre, sizeof(pre),
                                  canon, sizeof(canon), disp, sizeof(disp));
}

static int g_find_sep_ci(const char *s, const char *needle)
{
    size_t n = strlen(needle);
    const char *p;
    if (!s || !n) return -1;
    for (p = s; *p; p++)
    {
        size_t i;
        for (i = 0; i < n; i++)
            if (!p[i] || tolower((unsigned char)p[i]) != tolower((unsigned char)needle[i]))
                break;
        if (i == n) return (int)(p - s);
    }
    return -1;
}

static int g_process_move_line(const gi_info *info, const char *line, const char *cur_char,
                               int source_kind, const char *file, int file_is_movelist,
                               int ocr_low, g_doc_move_list *out)
{
    char norm[2048], work[2048];
    char *colon, *left, *right;
    char canon[192], disp[192], pre[1024], name[256];

    if (!line) return 0;
    g_norm_arrows(line, norm, sizeof(norm));
    g_trim_inplace(norm);
    if (!norm[0]) return 0;
    snprintf(work, sizeof(work), "%s", norm);
    g_trim_parenthetical_followup(work);
    g_trim_inplace(work);
    if (!work[0]) return 0;
    if (g_line_is_pure_input(line, info))
        return 0;

    /* prose: "Press Down,Forward,Punch (Stone Drop)" */
    {
        const char *pp = work;
        while (*pp && (isspace((unsigned char)*pp) || strchr("*!-._#", *pp))) pp++;
        if (!strncasecmp(pp, "press ", 6) || !strncasecmp(pp, "press\xC2\xA0", 9) ||
            !strncasecmp(pp, "presiona ", 9) || !strncasecmp(pp, "pressione ", 10) ||
            !strncasecmp(pp, "appuie ", 7) || !strncasecmp(pp, "pulse ", 6) ||
            !strncasecmp(pp, "premi ", 6))
        {
            char rest[1200];
            char pname[256] = "";
            char inp[512];
            const char *rp = pp;
            while (*rp && !isspace((unsigned char)*rp)) rp++;
            while (*rp && isspace((unsigned char)*rp)) rp++;
            snprintf(rest, sizeof(rest), "%s", rp);
            {
                char *lp = strchr(rest, '(');
                if (lp)
                {
                    char *end = strchr(lp + 1, ')');
                    if (end)
                    {
                        size_t n = (size_t)(end - lp - 1);
                        if (n < sizeof(pname))
                        {
                            memcpy(pname, lp + 1, n);
                            pname[n] = 0;
                        }
                    }
                }
            }
            if (pname[0])
            {
                g_clean_move_name(pname, pname, sizeof(pname));
                if (g_word_count(pname) > 5 || strchr(pname, '.') || g_name_rejected(pname))
                    pname[0] = 0;
            }
            if (!pname[0])
            {
                /* follow-up inside a rejected parenthetical:
                 * "(then ... press Down,Punch to perform expansion slam)" */
                char *lp = strchr(rest, '(');
                char *rp = lp ? strchr(lp + 1, ')') : NULL;
                if (lp && rp)
                {
                    char paren[512];
                    size_t pn = (size_t)(rp - lp - 1);
                    int pos_to_perf, pos_press = -1, scan;
                    if (pn >= sizeof(paren)) pn = sizeof(paren) - 1;
                    memcpy(paren, lp + 1, pn);
                    paren[pn] = 0;
                    pos_to_perf = g_find_sep_ci(paren, "to perform ");
                    if (pos_to_perf > 0)
                    {
                        for (scan = 0; scan < pos_to_perf; scan++)
                        {
                            int p2 = g_find_sep_ci(paren + scan, "press ");
                            if (p2 >= 0 && scan + p2 < pos_to_perf)
                                { pos_press = scan + p2; break; }
                        }
                        if (pos_press >= 0)
                        {
                            char altin[256], altname[256];
                            snprintf(altin, sizeof(altin), "%.*s", pos_to_perf - (pos_press + 6),
                                     paren + pos_press + 6);
                            g_trim_inplace(altin);
                            if (g_parse_input_notation(altin, info, canon, sizeof(canon), NULL))
                            {
                                snprintf(altname, sizeof(altname), "%s", paren + pos_to_perf + 11);
                                g_clean_move_name(altname, altname, sizeof(altname));
                                if (altname[0] && !g_name_rejected(altname) &&
                                    g_word_count(altname) <= 5)
                                {
                                    mi_input_display(canon, disp, sizeof(disp));
                                    g_doc_move_add(out, altname, canon, disp, cur_char, 1,
                                                   source_kind, file,
                                                   source_kind == 0 ? 0.80 : 0.45, ocr_low);
                                    return 1;
                                }
                            }
                        }
                    }
                }
            }
            {
                int cut = (int)strlen(rest);
                static const char *const cuts[] = {
                    " (", " to perform ", " to do ", " while ", " if ", " when ",
                    " then ", " or ", " to grab ", " to throw ", NULL
                };
                int ci;
                for (ci = 0; cuts[ci]; ci++)
                {
                    int pos = g_find_sep_ci(rest, cuts[ci]);
                    if (pos >= 0 && pos < cut) cut = pos;
                }
                if (cut >= (int)sizeof(inp)) cut = (int)sizeof(inp) - 1;
                memcpy(inp, rest, (size_t)cut);
                inp[cut] = 0;
                g_trim_inplace(inp);
            }
            if (inp[0] && g_parse_input_notation(inp, info, canon, sizeof(canon), NULL))
            {
                if (!pname[0])
                {
                    const char *np = NULL;
                    int pos;
                    pos = g_find_sep_ci(rest, " to perform ");
                    if (pos >= 0) np = rest + pos + 12;
                    else
                    {
                        pos = g_find_sep_ci(rest, " to do ");
                        if (pos >= 0) np = rest + pos + 7;
                    }
                    if (np)
                    {
                        int end = (int)strlen(np);
                        static const char *const stops[] = {
                            " if ", " when ", " while ", " then ", " (", ".", ",", ";", NULL
                        };
                        int si;
                        for (si = 0; stops[si]; si++)
                        {
                            int sp2 = g_find_sep_ci(np, stops[si]);
                            if (sp2 >= 0 && sp2 < end) end = sp2;
                        }
                        if (end >= (int)sizeof(pname)) end = (int)sizeof(pname) - 1;
                        memcpy(pname, np, (size_t)end);
                        pname[end] = 0;
                        g_clean_move_name(pname, pname, sizeof(pname));
                        if (g_word_count(pname) > 5 || strchr(pname, '.') || g_name_rejected(pname))
                            pname[0] = 0;
                    }
                }
                if (pname[0])
                {
                    mi_input_display(canon, disp, sizeof(disp));
                    g_doc_move_add(out, pname, canon, disp, cur_char, 1, source_kind, file,
                                   source_kind == 0 ? 0.90 : (ocr_low ? 0.50 : 0.70), ocr_low);
                    return 1;
                }
                return 0;
            }
            return 0;
        }
    }

    /* "INPUT - NAME" (HTML "+ A - Shield Crash", PDF/table lists) */
    {
        char wcopy[2048];
        char *sep = NULL;
        size_t sl = 3;
        snprintf(wcopy, sizeof(wcopy), "%s", work);
        sep = strstr(wcopy, " - ");
        if (!sep)
        {
            sep = strstr(wcopy, " \xE2\x80\x93 ");
            sl = 5;
        }
        if (!sep)
        {
            sep = strstr(wcopy, " \xE2\x80\x94 ");
            sl = 5;
        }
        if (sep)
        {
            char *lft = wcopy, *rgt = sep + sl;
            *sep = 0;
            g_trim_inplace(lft);
            g_trim_inplace(rgt);
            if (lft[0] && rgt[0] &&
                g_parse_input_notation(lft, info, canon, sizeof(canon), NULL))
            {
                g_clean_move_name(rgt, name, sizeof(name));
                if (name[0] && !g_name_rejected(name))
                {
                    mi_input_display(canon, disp, sizeof(disp));
                    g_doc_move_add(out, name, canon, disp, cur_char, 1, source_kind, file,
                                   source_kind == 0 ? 0.95 : (ocr_low ? 0.50 : 0.75), ocr_low);
                    return 1;
                }
                return 0;
            }
        }
    }

    colon = strchr(work, ':');
    {
        char *eq = strchr(work, '=');
        if (eq && !colon)
        {
            char *l = work, *r = eq + 1, icon[192], idisp[192];
            *eq = 0;
            g_trim_inplace(l); g_trim_inplace(r);
            if (r[0] && g_parse_input_notation(l, info, icon, sizeof(icon), NULL))
            {
                mi_input_display(icon, idisp, sizeof(idisp));
                g_trim_inplace(r);
                g_clean_move_name(r, name, sizeof(name));
                if (name[0] && !g_name_rejected(name) && g_word_count(name) >= 1)
                {
                    g_doc_move_add(out, name, icon, idisp, cur_char, 1, source_kind, file,
                                   source_kind == 0 ? 0.90 : (ocr_low ? 0.50 : 0.70), ocr_low);
                    return 1;
                }
            }
            *eq = '=';
        }
    }
    if (colon)
    {
        *colon = 0;
        left = work;
        right = colon + 1;
        g_trim_inplace(left);
        g_trim_inplace(right);
        if (!right[0])
            return 0;
        if (g_split_trailing_input(right, info, 1, pre, sizeof(pre),
                                   canon, sizeof(canon), disp, sizeof(disp)))
        {
            int steps = g_canon_step_count(canon);
            if (pre[0])
            {
                int ctx = file_is_movelist || cur_char[0] || g_is_generic_label(left);
                if (!ctx && g_word_count(pre) > 3)
                    return 0;
                if (!ctx && steps <= 1 && !g_canon_has_direction(canon))
                    return 0;
                if (g_is_generic_label(left) || cur_char[0] || file_is_movelist)
                    snprintf(name, sizeof(name), "%s", pre);
                else if (left[0])
                    snprintf(name, sizeof(name), "%s - %s", left, pre);
                else
                    snprintf(name, sizeof(name), "%s", pre);
            }
            else
                snprintf(name, sizeof(name), "%s", left);
            g_trim_inplace(name);
            g_clean_move_name(name, name, sizeof(name));
            if (g_name_rejected(name))
                return 0;
            g_doc_move_add(out, name, canon, disp, cur_char, 1, source_kind, file,
                           source_kind == 0 ? 0.95 : (ocr_low ? 0.50 : 0.75), ocr_low);
            return 1;
        }
        if (g_parse_input_prefix(right, info, canon, sizeof(canon)))
        {
            mi_input_display(canon, disp, sizeof(disp));
            g_clean_move_name(left, name, sizeof(name));
            if (name[0] && !g_name_rejected(name))
            {
                g_doc_move_add(out, name, canon, disp, cur_char, 1, source_kind, file,
                               source_kind == 0 ? 0.90 : (ocr_low ? 0.45 : 0.70), ocr_low);
                return 1;
            }
            return 0;
        }
        if (cur_char[0] || file_is_movelist)
        {
            if (g_is_generic_label(left) && right[0])
                snprintf(name, sizeof(name), "%s", right);
            else if (left[0] && right[0])
                snprintf(name, sizeof(name), "%s: %s", left, right);
            else
                snprintf(name, sizeof(name), "%s", left[0] ? left : right);
            g_trim_inplace(name);
            g_clean_move_name(name, name, sizeof(name));
            if (!g_name_rejected(name) && strlen(name) >= 3 && strlen(name) <= 60 &&
                g_word_count(name) <= 6)
            {
                g_doc_move_add(out, name, "", "", cur_char, 0, source_kind, file,
                               source_kind == 0 ? 0.40 : (ocr_low ? 0.20 : 0.30), ocr_low);
                return 1;
            }
        }
        return 0;
    }

    {
        const char *pp = work;
        while (*pp && (isspace((unsigned char)*pp) || strchr("*!-._#", *pp))) pp++;
        if (!strncasecmp(pp, "press ", 6))
            return 0;
    }
    if (g_split_trailing_input(work, info, 0, pre, sizeof(pre),
                               canon, sizeof(canon), disp, sizeof(disp)))
    {
        int steps = g_canon_step_count(canon);
        int ctx = file_is_movelist || cur_char[0];
        if (!pre[0]) return 0;
        if (!ctx && g_word_count(pre) > 4) return 0;
        if (!ctx && steps <= 1 && !g_canon_has_direction(canon)) return 0;
        if (g_word_count(pre) > 8) return 0;
        g_clean_move_name(pre, name, sizeof(name));
        if (g_name_rejected(name)) return 0;
        g_doc_move_add(out, name, canon, disp, cur_char, 1, source_kind, file,
                       source_kind == 0 ? 0.95 : (ocr_low ? 0.50 : 0.75), ocr_low);
        return 1;
    }
    return 0;
}

static int g_starts_upper(const char *s)
{
    while (s && *s && (isspace((unsigned char)*s) || strchr("!?*.-_#", *s)))
        s++;
    if (!s || !*s) return 0;
    if ((unsigned char)*s >= 0x80) return 1;
    return isupper((unsigned char)*s) != 0;
}

static int g_is_decorative(const char *s)
{
    int any = 0;
    for (; s && *s; s++)
    {
        if (isspace((unsigned char)*s)) continue;
        if (!strchr("-=_*#~+.", *s)) return 0;
        any = 1;
    }
    return any;
}

static int g_is_section_heading(const char *s)
{
    char low[160];
    g_ascii_lower(s ? s : "", low, sizeof(low));
    g_trim_inplace(low);
    return g_is_generic_label(low) ||
           strstr(low, "special attack") || strstr(low, "special move") ||
           strstr(low, "special lists") || strstr(low, "movelist") ||
           strstr(low, "move list") || strstr(low, "command list") ||
           strstr(low, "how to play") || strstr(low, "basic move") ||
           !strncmp(low, "special moves", 13) || !strncmp(low, "basic moves", 11) ||
           !strcmp(low, "special") || !strcmp(low, "basic") ||
           !strncmp(low, "grab", 4) || !strncmp(low, "moves", 5) ||
           !strncmp(low, "how to", 6) || !strncmp(low, "controls", 8) ||
           !strncmp(low, "combos", 6) || !strncmp(low, "story", 5) ||
           !strncmp(low, "modes", 5) || !strncmp(low, "the game", 8) ||
           !strncmp(low, "character", 9) || !strncmp(low, "all characters", 14) ||
           !strncmp(low, "more to be", 10) || !strncmp(low, "note", 4) ||
           !strncmp(low, "tips", 4) || !strncmp(low, "index", 5) ||
           !strncmp(low, "command", 7) || !strcmp(low, "running") ||
           !strcmp(low, "jumping") || !strncmp(low, "lying on", 8) ||
           !strncmp(low, "flight", 6) || !strncmp(low, "avenger power", 13) ||
           !strncmp(low, "normal mode", 11) || !strncmp(low, "bucky mode", 10) ||
           !strncmp(low, "palette", 7) || !strncmp(low, "passive skill", 13) ||
           !strncmp(low, "exclusive skill", 15) || !strncmp(low, "power grid", 10) ||
           !strncmp(low, "real name", 9) || !strncmp(low, "first appearance", 16) ||
           !strncmp(low, "sprite", 6) || !strncmp(low, "voices", 6) ||
           !strncmp(low, "personal quote", 14) || !strncmp(low, "strenght", 8) ||
           !strncmp(low, "strength", 8);
}

static int g_image_name_ok(const char *name)
{
    static const char *const stop[] = {
        "the","to","your","you","yourself","this","that","will","can","for","with",
        "and","of","is","are","them","opponent","opponents","enemy","enemies","button","buttons",
        "press","using","use","perform","performing","while","when","how","welcome",
        "control","controls","option","options","gameplay","screen","menu","game",
        "games","player","players","character","characters","moves","special","combo",
        "combos","once","time","times","again","each","other","first","now","try",
        "lets","let","basic","advanced","instructions","instruction","tutorial","mode",
        "level","stage","extra","secret","hidden","unlock","key","keys","also","only",
        "just","more","most","some","any","all","not","but","or","if","from","by","at",
        "as","an","a","into","out","over","under","than","then","so","very","well",
        "about","around","through","without","must","should","would","could","may",
        "might","does","do","did","has","have","had","be","been","being"
    };
    int letters = 0, bad = 0, i, max_run = 0, run = 0, words = 0, in = 0;
    char low[256], stripped[256];
    const char *src = name;
    size_t sl = 0;
    if (!name) return 0;
    while (*src && !isalnum((unsigned char)*src) && (unsigned char)*src < 0x80) src++;
    g_utf8_copy(stripped, sizeof(stripped), src, sizeof(stripped) - 1);
    sl = strlen(stripped);
    while (sl > 0 && (stripped[sl - 1] == '.' || stripped[sl - 1] == ',' ||
                      stripped[sl - 1] == ':' || stripped[sl - 1] == ';' ||
                      stripped[sl - 1] == '-' || stripped[sl - 1] == ' '))
        stripped[--sl] = 0;
    if (sl < 4 || sl > 80) return 0;
    if (islower((unsigned char)stripped[0])) return 0;
    if (strpbrk(stripped, "+={}[]<>@#$%^*~\\|,;:") != NULL) return 0;
    for (i = 0; stripped[i]; i++)
        if (isdigit((unsigned char)stripped[i])) return 0;
    g_ascii_lower(stripped, low, sizeof(low));
    if (!strncmp(low, "a ", 2) || !strncmp(low, "i ", 2) || !strncmp(low, "to ", 3) ||
        !strncmp(low, "the ", 4) || !strncmp(low, "press ", 6) ||
        !strncmp(low, "this ", 5) || !strncmp(low, "when ", 5) ||
        !strncmp(low, "how ", 4))
        return 0;
    for (i = 0; stripped[i]; i++)
    {
        unsigned char c = (unsigned char)stripped[i];
        if (isalnum(c)) { letters++; run++; if (run > max_run) max_run = run; }
        else { run = 0; if (c >= 0x80 || !(c == ' ' || c == '\'' || c == '-' || c == '.' || c == '_' || c == '(' || c == ')')) bad++; }
        if (isalnum(c) || c >= 0x80) { if (!in) { words++; in = 1; } }
        else in = 0;
    }
    if (letters < 4 || max_run < 3) return 0;
    if (bad > (int)strlen(stripped) / 3) return 0;
    if (words > 5) return 0;
    if (words == 1 && strlen(low) < 5) return 0;
    {
        char work[256], *w, *save = NULL;
        size_t k;
        snprintf(work, sizeof(work), "%s", low);
        for (w = strtok_r(work, " \t()[]{}-_,.:;'\"/", &save); w;
             w = strtok_r(NULL, " \t()[]{}-_,.:;'\"/", &save))
        {
            if (!w[0]) continue;
            for (k = 0; k < sizeof(stop) / sizeof(stop[0]); k++)
                if (!strcmp(w, stop[k]))
                    return 0;
        }
    }
    {
        int upper = 0, lower = 0, alpha = 0;
        for (i = 0; stripped[i]; i++)
        {
            if (isalpha((unsigned char)stripped[i]))
            {
                alpha++;
                if (isupper((unsigned char)stripped[i])) upper++;
                else if (islower((unsigned char)stripped[i])) lower++;
            }
        }
        if (alpha > 0 && upper == alpha && alpha <= 4) return 0;
        if (lower > 0)
        {
            /* mixed title-case names: reject stray lowercase words */
            const char *q = stripped;
            while (*q)
            {
                char wd[64];
                size_t wl = 0;
                while (*q && isspace((unsigned char)*q)) q++;
                while (*q && !isspace((unsigned char)*q) && wl + 1 < sizeof(wd))
                    wd[wl++] = *q++;
                wd[wl] = 0;
                if (wl > 0 && islower((unsigned char)wd[0]))
                {
                    static const char *const conn[] = {
                        "of", "the", "and", "or", "to", "in", "on", "a", "an",
                        "with", "from", "for", "vs", "de", "del", "la", "el", NULL
                    };
                    int k, ok = 0;
                    for (k = 0; conn[k]; k++)
                        if (!strcmp(wd, conn[k])) { ok = 1; break; }
                    if (!ok && wl < 4) return 0;
                }
            }
        }
    }
    return 1;
}
static const char *g_ci_strstr(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return hay;
    for (; hay && *hay; hay++)
    {
        size_t i;
        for (i = 0; i < n; i++)
            if (!hay[i] || tolower((unsigned char)hay[i]) != tolower((unsigned char)needle[i]))
                break;
        if (i == n) return hay;
    }
    return NULL;
}

static int g_extract_ocr_pending_name(const char *line, char *out, size_t cap)
{
    const char *cuts[] = { " - available", " available", " at level", " - level",
                           " avallable", " vallble", " avallble", " vailable" };
    char work[512];
    size_t i, best = 0;
    int have = 0;
    if (!out || cap == 0) return 0;
    out[0] = 0;
    snprintf(work, sizeof(work), "%s", line ? line : "");
    for (i = 0; i < sizeof(cuts) / sizeof(cuts[0]); i++)
    {
        const char *p = g_ci_strstr(work, cuts[i]);
        if (p)
        {
            size_t pos = (size_t)(p - work);
            if (!have || pos < best) { best = pos; have = 1; }
        }
    }
    if (have) work[best] = 0;
    {
        size_t n = strlen(work);
        while (n > 0 && (isspace((unsigned char)work[n - 1]) || work[n - 1] == '-' ||
                         work[n - 1] == ':'))
            work[--n] = 0;
    }
    g_trim_inplace(work);
    if (have && work[0] && g_image_name_ok(work))
        g_utf8_copy(out, cap, work, cap - 1);
    return have;
}


static int g_match_character(const gi_info *info, const char *hint, double *score_out);

static int g_ocr_class_heading(const gi_info *info, const char *line, char *out, size_t cap)
{
    char work[2048], *tok, *save = NULL;
    int found = 0;
    snprintf(work, sizeof(work), "%s", line ? line : "");
    for (tok = strtok_r(work, " \t\r\n,.;:()[]{}-_/#|+", &save); tok;
         tok = strtok_r(NULL, " \t\r\n,.;:()[]{}-_/#|+", &save))
    {
        size_t n = strlen(tok), k;
        double sc = 0.0;
        int ci;
        if (n < 3 || n > 20) continue;
        for (k = 0; k < n; k++)
            if (!(tok[k] >= 'A' && tok[k] <= 'Z')) break;
        if (k != n) continue;
        ci = g_match_character(info, tok, &sc);
        if (ci >= 0 && sc >= 0.9 && strcmp(info->characters[ci].id, "general") != 0)
        {
            snprintf(out, cap, "%s", info->characters[ci].id);
            found = 1;
            break;
        }
    }
    return found;
}

static int g_ocr_input_lenient(const char *line, const gi_info *info,
                               char *out, size_t cap)
{
    char norm[1024], work[1024], *tok, *save = NULL;
    char dirs[16][8], btns[8][8];
    int nd = 0, nb = 0, i, found_button = 0;
    size_t used = 0;

    if (out && cap) out[0] = 0;
    if (!line || !line[0]) return 0;
    g_norm_arrows(line, norm, sizeof(norm));
    g_ascii_lower(norm, work, sizeof(work));
    for (tok = strtok_r(work, " \t\r\n,.;:()[]{}/|&+\"'", &save); tok;
         tok = strtok_r(NULL, " \t\r\n,.;:()[]{}/|&+\"'", &save))
    {
        char canon[32];
        const char *kw;
        if (!tok[0]) continue;
        if (!strcmp(tok, "slash") || !strncmp(tok, "button", 6) ||
            !strncmp(tok, "bution", 6) || !strncmp(tok, "buton", 5) ||
            !strcmp(tok, "attack") || !strcmp(tok, "punch") || !strcmp(tok, "hit"))
        {
            if (nb == 0 || strcmp(btns[nb - 1], "A") != 0)
                if (nb < 8) snprintf(btns[nb++], sizeof(btns[0]), "A");
            found_button = 1;
            continue;
        }
        if (!strcmp(tok, "kick")) { if (nb < 8) snprintf(btns[nb++], sizeof(btns[0]), "A2"); found_button = 1; continue; }
        if (!strcmp(tok, "jump")) { if (nb < 8) snprintf(btns[nb++], sizeof(btns[0]), "J"); found_button = 1; continue; }
        if (!strcmp(tok, "special") || !strcmp(tok, "block") || !strcmp(tok, "guard"))
        { if (nb < 8) snprintf(btns[nb++], sizeof(btns[0]), "S"); found_button = 1; continue; }
        kw = g_lookup_kw(tok, tok);
        if (kw && strlen(kw) <= 2)
        {
            int is_btn = g_is_button_step_part(kw);
            if (is_btn) { if (nb < 8) snprintf(btns[nb++], sizeof(btns[0]), "%s", kw); found_button = 1; }
            else if (nd < 16 && strcmp(kw, "DF") && strcmp(kw, "DB") &&
                     strcmp(kw, "UF") && strcmp(kw, "UB"))
                snprintf(dirs[nd++], sizeof(dirs[0]), "%s", kw);
            continue;
        }
        if (mi_step_canonical(tok, canon, sizeof(canon)))
        {
            int is_btn = g_is_button_step_part(canon);
            if (is_btn) { if (nb < 8) snprintf(btns[nb++], sizeof(btns[0]), "%s", canon); found_button = 1; }
            else if (!strchr(canon, '+') && strcmp(canon, "DF") && strcmp(canon, "DB") &&
                     strcmp(canon, "UF") && strcmp(canon, "UB") &&
                     (strlen(canon) == 1))
            {
                if (nd < 16) snprintf(dirs[nd++], sizeof(dirs[0]), "%s", canon);
            }
            continue;
        }
    }
    if (!found_button) return 0;
    for (i = 0; i < nd && used + 2 < cap; i++)
    {
        if (used) out[used++] = ' ';
        used += (size_t)snprintf(out + used, cap - used, "%s", dirs[i]);
    }
    for (i = 0; i < nb && used + 2 < cap; i++)
    {
        if (i > 0 && !strcmp(btns[i], btns[i - 1])) continue;
        if (used) out[used++] = ' ';
        used += (size_t)snprintf(out + used, cap - used, "%s", btns[i]);
    }
    (void)info;
    return out[0] != 0;
}

static int g_ocr_input_token(const char *tok, size_t len)
{
    static const char *const words[] = {
        "down", "up", "forward", "backward", "back", "attack", "attacks",
        "special", "jump", "kick", "punch", "button", "buttons", "hold",
        "while", "running", "in", "air", "or", "and", "grabbing", "grab",
        "on", "ground", "then", "press", "repeatedly", "diagonal", "low",
        "move", "moves", "kick", "punch", "after", "before", "from", "to",
        "the", "a", "an", "release", "costs", "life", "mp", "hp", "energy",
        NULL
    };
    char tmp[64];
    size_t i;
    if (!tok || len == 0 || len >= sizeof(tmp)) return 0;
    for (i = 0; i < len; i++)
    {
        unsigned char c = (unsigned char)tok[i];
        tmp[i] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    }
    tmp[len] = 0;
    for (i = 0; words[i]; i++)
        if (!strcmp(tmp, words[i])) return 1;
    return 0;
}

static int g_split_move_pairs(const char *s, char out[][1024], int n, int max)
{
    char work[1024];
    snprintf(work, sizeof(work), "%s", s ? s : "");
    while (work[0] && n < max)
    {
        char *c1 = strchr(work, ':');
        char *c2;
        char *split = NULL;
        char *q;
        if (!c1)
        {
            g_trim_inplace(work);
            if (work[0])
            {
                snprintf(out[n], 1024, "%s", work);
                n++;
            }
            break;
        }
        /* Only apply when the text after the first colon starts like an
         * input notation; avoids touching ordinary prose with two colons. */
        q = c1 + 1;
        while (*q == ' ') q++;
        {
            char *ts = q;
            char tlow[32];
            size_t tl = 0;
            while (*q && !isspace((unsigned char)*q) && *q != ',' && *q != ';' && tl + 1 < sizeof(tlow))
                tlow[tl++] = *q++;
            tlow[tl] = 0;
            (void)ts;
            if (!g_ocr_input_token(tlow, tl))
            {
                g_trim_inplace(work);
                if (work[0])
                {
                    snprintf(out[n], 1024, "%s", work);
                    n++;
                }
                break;
            }
        }
        c2 = strchr(c1 + 1, ':');
        if (!c2)
        {
            g_trim_inplace(work);
            if (work[0])
            {
                snprintf(out[n], 1024, "%s", work);
                n++;
            }
            break;
        }
        /* Find the first word after the input notation that is not an
         * input/control keyword: that is the start of the next move name. */
        q = c1 + 1;
        while (q < c2)
        {
            char *ts;
            size_t tl;
            while (q < c2 && (isspace((unsigned char)*q) || *q == ',' || *q == ';'))
                q++;
            if (q >= c2) break;
            ts = q;
            while (q < c2 && !isspace((unsigned char)*q) && *q != ',' && *q != ';') q++;
            tl = (size_t)(q - ts);
            while (tl > 0 && !isalnum((unsigned char)ts[tl - 1])) tl--;
            while (tl > 0 && !isalnum((unsigned char)ts[0])) { ts++; tl--; }
            if (tl > 0 && !g_ocr_input_token(ts, tl))
            {
                split = ts;
                break;
            }
        }
        if (!split || split <= work || split >= c2)
        {
            g_trim_inplace(work);
            if (work[0])
            {
                snprintf(out[n], 1024, "%s", work);
                n++;
            }
            break;
        }
        {
            size_t l = (size_t)(split - work);
            char head[1024];
            if (l >= sizeof(head)) l = sizeof(head) - 1;
            memcpy(head, work, l);
            head[l] = 0;
            g_trim_inplace(head);
            if (head[0])
            {
                snprintf(out[n], 1024, "%s", head);
                n++;
            }
            snprintf(work, sizeof(work), "%s", split);
        }
    }
    return n;
}

static int g_split_columns_line(const char *line, char segs[][1024], int max)
{
    int n = 0;
    const char *p = line ? line : "";
    size_t len = strlen(p);
    while (n < max)
    {
        const char *tab = strchr(p, '\t');
        const char *end = NULL;
        int used_tab = 0;
        if (tab)
        {
            end = tab;
            used_tab = 1;
        }
        else
        {
            const char *q = p;
            while (*q)
            {
                if (*q == ' ' || *q == '\t')
                {
                    const char *st = q;
                    while (*q == ' ' || *q == '\t') q++;
                    if (q - st >= 3) { end = st; break; }
                }
                else q++;
            }
            if (!end) end = p + strlen(p);
        }
        {
            size_t sl = (size_t)(end - p);
            char base[1024];
            if (sl >= 1023) sl = 1023;
            memcpy(base, p, sl);
            base[sl] = 0;
            g_trim_inplace(base);
            if (base[0])
                n = g_split_move_pairs(base, segs, n, max);
        }
        if (used_tab)
        {
            p = tab + 1;
            if (*p == 0) break;
        }
        else
        {
            if (end >= p + (ptrdiff_t)len) break;
            p = end;
            while (*p == ' ' || *p == '\t') p++;
            if (!*p) break;
        }
    }
    return n;
}

static int g_line_is_pure_input(const char *line, const gi_info *info)
{
    char norm[1024], canon[192];
    if (!line || !line[0]) return 0;
    g_norm_arrows(line, norm, sizeof(norm));
    g_trim_inplace(norm);
    if (!norm[0]) return 0;
    if (strstr(norm, " - ") || strstr(norm, ":") || strstr(norm, "=") ||
        strstr(norm, "(") || strstr(norm, ")"))
        return 0;
    return g_parse_input_notation(norm, info, canon, sizeof(canon), NULL) ? 1 : 0;
}

static int g_text_list_name_ok(const char *s)
{
    char tmp[256];
    int i, alpha = 0, lower = 0, upper = 0;
    if (!s) return 0;
    g_clean_move_name(s, tmp, sizeof(tmp));
    if (strlen(tmp) < 3 || strlen(tmp) > 64) return 0;
    if (g_word_count(tmp) < 1 || g_word_count(tmp) > 6) return 0;
    if (!g_starts_upper(tmp)) return 0;
    if (strpbrk(tmp, ".?!:;+={}[]<>@#$%^*~\\|") != NULL) return 0;
    if (g_name_rejected(tmp)) return 0;
    for (i = 0; tmp[i]; i++)
    {
        if (isalpha((unsigned char)tmp[i]))
        {
            alpha++;
            if (islower((unsigned char)tmp[i])) lower++;
            else upper++;
        }
    }
    if (alpha < 3) return 0;
    if (upper == 0 && lower == 0) return 0;
    if (lower == 0 && alpha <= 4) return 0;
    (void)upper;
    (void)lower;
    return 1;
}

static int g_line_is_move_section_heading(const char *line)
{
    char low[256];
    if (!line) return 0;
    g_ascii_lower(line, low, sizeof(low));
    g_trim_inplace(low);
    if (strlen(low) > 60 || strchr(low, '.') || g_word_count(low) > 4 ||
        strstr(low, " - "))
        return 0;
    if (strstr(low, "general command")) return 0;
    return strstr(low, "special attacks") || strstr(low, "personal command") ||
           strstr(low, "special moves") || strstr(low, "move list") ||
           strstr(low, "moves list") || strstr(low, "movelist") ||
           strstr(low, "movimientos") || strstr(low, "comandos") ||
           strstr(low, "mosse") || strstr(low, "comandi") ||
           strstr(low, "movimenti");
}

static int g_line_is_table_break(const char *line)
{
    char low[256];
    g_ascii_lower(line ? line : "", low, sizeof(low));
    g_trim_inplace(low);
    if (!low[0]) return 0;
    if (!strcmp(low, "controls") || !strcmp(low, "players") ||
        !strcmp(low, "gameplay") || !strcmp(low, "credits") ||
        !strcmp(low, "information") || !strcmp(low, "summary") ||
        !strcmp(low, "contents") || !strcmp(low, "button layout") ||
        !strcmp(low, "controls:") || !strcmp(low, "players:"))
        return 1;
    return 0;
}

static int g_line_is_table_header(const char *line)
{
    char low[256];
    g_ascii_lower(line ? line : "", low, sizeof(low));
    return strstr(low, "button") && (strstr(low, "sprite") || strstr(low, "action"));
}

static int g_parse_move_document_table(const gi_info *info, char lines[][2048], int nlines,
                                       const char *file, int source_kind, int ocr_low,
                                       g_doc_move_list *out)
{
    int i, added_start = out->count;
    int section_ok = g_is_movelist_only_filename(file) ? 1 : 0;
    char table_char[256] = "";
    int partner_next = 0;
    for (i = 0; i < nlines; i++)
    {
        char segs[8][1024];
        int ns, c;
        if (!lines[i][0] || g_is_decorative(lines[i])) continue;
        if (g_line_is_table_header(lines[i])) continue;
        if (g_line_is_move_section_heading(lines[i]))
        {
            section_ok = 1;
            continue;
        }
        if (g_line_is_table_break(lines[i]))
        {
            section_ok = 0;
            continue;
        }
        if (!section_ok) continue;
        {
            char lowline[256];
            g_ascii_lower(lines[i], lowline, sizeof(lowline));
            if (strstr(lowline, "partner assist"))
            {
                partner_next = 1;
                continue;
            }
            if (partner_next && !strchr(lines[i], ' '))
            {
                partner_next = 0;
                continue;
            }
            partner_next = 0;
        }
        ns = g_split_columns_line(lines[i], segs, 8);
        for (c = 0; c < ns; c++)
        {
            char *seg = segs[c];
            double sc = 0.0;
            int ci;
            if (!seg[0] || g_is_decorative(seg)) continue;
            if (g_line_is_table_header(seg)) continue;
            if (g_line_is_move_section_heading(seg)) { section_ok = 1; continue; }
            if (g_line_is_table_break(seg)) { section_ok = 0; continue; }
            if (g_line_looks_like_move(seg, info)) continue;
            ci = g_match_character(info, seg, &sc);
            if (ci >= 0 && sc >= 0.72 && strcmp(info->characters[ci].id, "general") != 0)
            {
                snprintf(table_char, sizeof(table_char), "%s", info->characters[ci].id);
                continue;
            }
            {
                char ch_head[128];
                if (g_ocr_class_heading(info, seg, ch_head, sizeof(ch_head)))
                {
                    snprintf(table_char, sizeof(table_char), "%s", ch_head);
                    continue;
                }
            }
            if (g_is_section_heading(seg)) continue;
            if (!g_text_list_name_ok(seg)) continue;
            g_doc_move_add(out, seg, "", "", table_char, 0, source_kind, file,
                           source_kind == 0 ? 0.35 : 0.28, ocr_low);
        }
    }
    return out->count - added_start;
}

static void g_parse_move_document(const gi_info *info, const char *text, const char *file,
                                  int source_kind, int file_is_movelist, int ocr_low,
                                  g_doc_move_list *out)
{
    char *copy = g_strdup(text ? text : "");
    static char lines[4096][2048];
    int nlines = 0, i;
    char cur_char[256] = "";
    char pending_name[8][256];
    int pending_ok[8];
    int pending_cut[8];
    int count_before = out->count;
    int table_mode = 0;
    int section_ok = 0;
    char *p = copy;
    int c;

    memset(pending_name, 0, sizeof(pending_name));
    memset(pending_ok, 0, sizeof(pending_ok));
    memset(pending_cut, 0, sizeof(pending_cut));

    while (p && *p && nlines < 4096)
    {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        snprintf(lines[nlines], sizeof(lines[nlines]), "%s", p);
        g_trim_inplace(lines[nlines]);
        nlines++;
        p = nl ? nl + 1 : NULL;
    }
    for (i = 0; i < nlines; i++)
    {
        if (g_line_is_move_section_heading(lines[i])) { table_mode = 1; break; }
    }
    for (i = 0; i < nlines; i++)
    {
        char segs[8][1024];
        int ns;
        if (!lines[i][0] || g_is_decorative(lines[i]))
            continue;
        if (g_line_is_move_section_heading(lines[i]))
        {
            table_mode = 1;
            section_ok = 1;
            continue;
        }
        if (g_line_is_table_break(lines[i]))
        {
            section_ok = 0;
            if (table_mode) continue;
        }
        if (g_line_is_table_header(lines[i]))
            continue;
        if (table_mode && !section_ok)
            continue;
        ns = g_split_columns_line(lines[i], segs, 8);
        for (c = 0; c < ns; c++)
        {
            char line[2048];
            char *colon;
            snprintf(line, sizeof(line), "%s", segs[c]);
            g_trim_inplace(line);
            if (!line[0] || g_is_decorative(line))
                continue;
            if (c >= 8) c = 7;
            if (g_line_is_move_section_heading(line))
            {
                table_mode = 1;
                section_ok = 1;
                continue;
            }
            if (g_line_is_table_break(line))
            {
                section_ok = 0;
                continue;
            }
            if (g_line_is_table_header(line))
                continue;
            if (table_mode && !section_ok)
                continue;
            if (source_kind == 1 && file_is_movelist)
            {
                char ch_head[128];
                if (g_ocr_class_heading(info, line, ch_head, sizeof(ch_head)))
                {
                    snprintf(cur_char, sizeof(cur_char), "%s", ch_head);
                    pending_ok[c] = 0;
                    pending_cut[c] = 0;
                    continue;
                }
            }
            if (pending_ok[c] && (source_kind == 1 || (table_mode && section_ok)))
            {
                char canon[192], disp[192];
                char combined[512];
                int lenient_ok = 0;
                int accept = 0;
                snprintf(combined, sizeof(combined), "%s", line);
                g_trim_parenthetical_followup(combined);
                if (source_kind == 0 &&
                    (strstr(combined, " - ") || strchr(combined, ':')))
                {
                    pending_ok[c] = 0;
                    pending_cut[c] = 0;
                }
                else if (g_parse_input_notation(combined, info, canon, sizeof(canon), NULL))
                {
                    int steps = g_canon_step_count(canon);
                    if (source_kind == 1)
                        accept = (pending_cut[c] || g_canon_has_direction(canon) || steps > 1);
                    else
                        accept = (pending_cut[c] || g_canon_has_direction(canon) || steps > 1 ||
                                  (steps == 1 && g_word_count(combined) <= 2));
                }
                if (!accept && source_kind == 1)
                {
                    lenient_ok = g_ocr_input_lenient(combined, info, canon, sizeof(canon));
                    if (lenient_ok && (pending_cut[c] || g_canon_has_direction(canon) ||
                                       g_ci_strstr(combined, "button") != NULL ||
                                       g_ci_strstr(combined, "bution") != NULL ||
                                       g_ci_strstr(combined, "buton") != NULL ||
                                       g_ci_strstr(combined, "slash") != NULL))
                        accept = 2;
                }
                if (accept)
                {
                    int sk = source_kind == 1 ? 1 : source_kind;
                    double conf;
                    mi_input_display(canon, disp, sizeof(disp));
                    if (sk == 1)
                        conf = pending_cut[c] ? (lenient_ok ? 0.50 : 0.65) : (lenient_ok ? 0.42 : 0.50);
                    else
                        conf = 0.85;
                    g_doc_move_add(out, pending_name[c], canon, disp, cur_char, 1, sk, file,
                                   conf, ocr_low);
                    pending_ok[c] = 0;
                    pending_cut[c] = 0;
                    continue;
                }
            }
            colon = strchr(line, ':');
            if (colon)
            {
                char *after = colon + 1;
                g_trim_inplace(after);
                if (!after[0])
                {
                    *colon = 0;
                    g_trim_inplace(line);
                    {
                        char low[256];
                        int is_sec;
                        g_ascii_lower(line, low, sizeof(low));
                        is_sec = g_is_section_heading(line) ||
                                 g_name_rejected(line) ||
                                 !strcmp(low, "commands") || !strcmp(low, "basic") ||
                                 !strcmp(low, "lying on ground") || !strcmp(low, "running") ||
                                 !strcmp(low, "jumping") || !strcmp(low, "grab") ||
                                 !strcmp(low, "special") || !strcmp(low, "avenger power") ||
                                 strstr(low, "flight") || strstr(low, "mode") ||
                                 strstr(low, "palette") || strstr(low, "power") ||
                                 strstr(low, "normal mode") || strstr(low, "assist") ||
                                 strstr(low, "partner");
                        if (!table_mode && !is_sec && strlen(line) >= 2)
                            snprintf(cur_char, sizeof(cur_char), "%s", line);
                    }
                    pending_ok[c] = 0;
                    pending_cut[c] = 0;
                    continue;
                }
            }
            if (g_process_move_line(info, line, cur_char, source_kind, file,
                                    file_is_movelist, ocr_low, out))
            {
                pending_ok[c] = 0;
                pending_cut[c] = 0;
                continue;
            }
            if (!colon && file_is_movelist && !pending_ok[c] &&
                ((source_kind == 1) || (table_mode && section_ok)))
            {
                char cand[256];
                int cut_found = 0;
                char tcanon[192];
                cand[0] = 0;
                if (source_kind == 1)
                    cut_found = g_extract_ocr_pending_name(line, cand, sizeof(cand));
                if (!cut_found && g_starts_upper(line) && !strchr(line, '!') &&
                    !strchr(line, '?') &&
                    !(strchr(line, '.') && strchr(line, '.')[1] != 0) &&
                    g_word_count(line) <= 4 &&
                    !g_line_looks_like_move(line, info) &&
                    !g_parse_input_notation(line, info, tcanon, sizeof(tcanon), NULL))
                {
                    snprintf(cand, sizeof(cand), "%s", line);
                    g_trim_inplace(cand);
                    g_clean_move_name(cand, cand, sizeof(cand));
                    if (source_kind == 1)
                    {
                        if (!g_image_name_ok(cand)) cand[0] = 0;
                    }
                    else
                    {
                        if (!g_text_list_name_ok(cand) && !g_image_name_ok(cand)) cand[0] = 0;
                    }
                }
                if (cand[0] && source_kind == 1 && file_is_movelist)
                {
                    char cl[128];
                    g_ascii_lower(cand, cl, sizeof(cl));
                    if (!strncmp(cl, "speed ", 6) || !strncmp(cl, "spee ", 5))
                        cand[0] = 0;
                }
                if (cand[0] && !g_is_section_heading(cand) && !g_name_rejected(cand))
                {
                    snprintf(pending_name[c], sizeof(pending_name[c]), "%s", cand);
                    pending_ok[c] = 1;
                    pending_cut[c] = cut_found;
                    continue;
                }
            }
            if (!colon && source_kind == 0 && file_is_movelist &&
                !strstr(line, " - ") && !g_line_looks_like_move(line, info))
            {
                int j, next_move = 0, seen = 0;
                if (g_starts_upper(line) && strlen(line) >= 2 && strlen(line) <= 90 &&
                    !strchr(line, '.') && !strchr(line, '!') && !strchr(line, '?') &&
                    g_word_count(line) <= 8)
                {
                    for (j = i + 1; j < nlines && seen < 4; j++)
                    {
                        char nxt[2048];
                        snprintf(nxt, sizeof(nxt), "%s", lines[j]);
                        g_trim_inplace(nxt);
                        if (!nxt[0] || g_is_decorative(nxt)) continue;
                        seen++;
                        if (g_line_looks_like_move(nxt, info))
                        {
                            next_move = 1;
                            break;
                        }
                    }
                }
                if (next_move && !g_is_section_heading(line) && !g_name_rejected(line) &&
                    g_word_count(line) <= 6)
                {
                    double hsc = 0.0;
                    if (g_match_character(info, line, &hsc) >= 0)
                        snprintf(cur_char, sizeof(cur_char), "%s", line);
                }
            }
        }
    }
    if (out->count == count_before)
    {
        g_parse_move_document_table(info, lines, nlines, file, source_kind, ocr_low, out);
    }
    free(copy);
}

/* ======================================================================== */
/* Controls, notes, description                                             */
/* ======================================================================== */

static int g_action_has_control_verb(const char *action)
{
    static const char *const verbs[] = {
        "attack", "jump", "special", "move", "run", "block", "guard", "start",
        "select", "pause", "dodge", "grab", "throw", "shoot", "use", "confirm",
        "cancel", "kick", "punch", "action", "walk", "direction", "change", "value",
        "menu", "accept", "return", "quit", "exit",
        "screenshot", "save", "load", "switch", "dash", "roll", "crouch", "duck",
        "atac", "salt", "especial", "mover", "direcc", "correr", "bloqu", "agarr",
        "lanz", "empez", "seleccion", "selecci", "pausa", "esquiv", "dispar", "usar",
        "patada", "pu\xC3\xB1", "puno", "golpe", "acci", "agach", "camin",
        "attacc", "muov", "corsa", "blocca", "afferra", "lancia", "inizia",
        "seleziona", "schiva", "spara", "calcio", "pugno", "azione", "cammina",
        "mov", "corr", "comec", "selecion", "esquiva", "atir", "chute", "soco",
        "acao", "a\xC3\xA7\xC3\xA3o", "andar",
        "attaqu", "sp\xC3\xA9" "cial", "d\xC3\xA9plac", "deplac", "courir", "sais", "lanc",
        "commenc", "s\xC3\xA9lection", "esquiv", "util", "coup", "poing", "marcher",
        "angriff", "sprung", "spezial", "beweg", "lauf", "greif", "wirf", "auswahl",
        "ausweich", "schie", "benutz", "faust", "tritt", "gehen",
        "\xCE\xB5\xCF\x80\xCE\xAF\xCE\xB8\xCE\xB5\xCF\x83\xCE\xB7", "\xCE\xAC\xCE\xBB\xCE\xBC\xCE\xB1",
        "\xCE\xB5\xCE\xB9\xCE\xB4\xCE\xB9\xCE\xBA\xCF\x8C", "\xCE\xBA\xCE\xAF\xCE\xBD\xCE\xB7\xCF\x83\xCE\xB7",
        "\xCF\x84\xCF\x81\xCE\xAD\xCE\xBE\xCE\xB9\xCE\xBC\xCE\xBF", "\xCE\xBC\xCF\x80\xCE\xBB\xCE\xBF\xCE\xBA",
        "\xCE\xAC\xCE\xBC\xCF\x85\xCE\xBD\xCE\xB1", "\xCF\x80\xCE\xB9\xCE\xAC\xCF\x83\xCE\xB9\xCE\xBC\xCE\xBF",
        "\xCF\x81\xCE\xAF\xCF\x88\xCE\xB7", "\xCE\xAD\xCE\xBD\xCE\xB1\xCF\x81\xCE\xBE\xCE\xB7",
        "\xCE\xB5\xCF\x80\xCE\xB9\xCE\xBB\xCE\xBF\xCE\xB3\xCE\xAE", "\xCF\x80\xCE\xB1\xCF\x8D\xCF\x83\xCE\xB7",
        "\xCE\xB1\xCF\x80\xCE\xBF\xCF\x86\xCF\x85\xCE\xB3\xCE\xAE",
        "\xCF\x87\xCF\x81\xCE\xAE\xCF\x83\xCE\xB7", "\xCE\xB3\xCF\x81\xCE\xBF\xCE\xB8\xCE\xB9\xCE\xAC",
        "\xCE\xBA\xCE\xBB\xCF\x8E\xCF\x84\xCF\x83\xCE\xB7\xCE\xBC\xCE\xB1", "\xCE\xB2\xCE\xAE\xCE\xBC\xCE\xB1",
        "\xE6\x94\xBB\xE6\x92\x83", "\xE3\x82\xB8\xE3\x83\xA3\xE3\x83\xB3\xE3\x83\x97",
        "\xE5\xBF\x85\xE6\xAE\xBA", "\xE7\xA7\xBB\xE5\x8B\x95", "\xE3\x83\x80\xE3\x83\x83\xE3\x82\xB7\xE3\x83\xA5",
        "\xE3\x82\xAC\xE3\x83\xBC\xE3\x83\x89", "\xE3\x81\xA4\xE3\x81\x8B\xE3\x82\x80",
        "\xE6\x8A\x95\xE3\x81\x92\xE3\x82\x8B", "\xE3\x82\xB9\xE3\x82\xBF\xE3\x83\xBC\xE3\x83\x88",
        "\xE9\x81\xB8\xE6\x8A\x9E", "\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA", "\xE5\x9B\x9E\xE9\x81\xBF",
        "\xE5\xB0\x84\xE6\x92\x83", "\xE4\xBD\xBF\xE7\x94\xA8", "\xE3\x83\x91\xE3\x83\xB3\xE3\x83\x81",
        "\xE3\x82\xAD\xE3\x83\x83\xE3\x82\xAF", "\xE6\xAD\xA9\xE3\x81\x8F"
    };
    char low[256];
    size_t i, vlen;
    const char *p;
    g_ascii_lower(action ? action : "", low, sizeof(low));
    for (i = 0; i < sizeof(verbs) / sizeof(verbs[0]); i++)
    {
        const char *v = verbs[i];
        vlen = strlen(v);
        p = low;
        while ((p = strstr(p, v)) != NULL)
        {
            int before_ok = (p == low) || !isalnum((unsigned char)p[-1]);
            int exact_word = !strcmp(v, "up") || !strcmp(v, "down") ||
                             !strcmp(v, "left") || !strcmp(v, "right") ||
                             !strcmp(v, "use") || !strcmp(v, "run") ||
                             !strcmp(v, "save") || !strcmp(v, "load") ||
                             !strcmp(v, "exit") || !strcmp(v, "menu");
            int after_ok = !exact_word || !isalnum((unsigned char)p[vlen]);
            if (before_ok && after_ok)
                return 1;
            p += vlen;
        }
    }
    return 0;
}

static int g_key_looks_valid(const char *key)
{
    static const char *const named[] = {
        "enter", "return", "escape", "esc", "space", "spacebar", "tab",
        "backspace", "delete", "insert", "home", "end", "page up", "page down",
        "shift", "left shift", "right shift", "ctrl", "left ctrl", "right ctrl",
        "alt", "left alt", "right alt", "arrow keys", "arrows", "arrow",
        "numpad", "numpad 1", "numpad 2", "numpad 3", "numpad 4", "numpad 5",
        "numpad 6", "numpad 7", "numpad 8", "numpad 9", "numpad 0", "keypad 8",
        "keypad 2", "keypad 4", "keypad 6", "keypad 5", "number pad", "dpaddown",
        "dpadup", "dpadleft", "dpadright", "start", "select", "mode", "pause",
        "capslock", "print screen", "scroll lock", "menu", "keypad enter",
        "left", "right", "up", "down", "wasd", "p1", "p2", "p3", "p4", "player 1",
        "player 2", "player 3", "player 4", "joystick", "d-pad", "dpad", "run",
        "accion", "atacar", "saltar", "especial", "disparo", "bloqueo"
    };
    size_t n = strlen(key), i;
    int letters = 0, has_lower = 0;
    char low[128], compact[64];
    size_t cu = 0;
    if (n < 1 || n > 32) return 0;
    if (g_word_count(key) > 2) return 0;
    if (g_is_generic_label(key)) return 0;
    for (i = 0; i < n; i++)
    {
        unsigned char c = (unsigned char)key[i];
        if (isalpha(c) || c >= 0x80) letters++;
        if (c >= 'a' && c <= 'z') has_lower = 1;
        if (!(isalnum(c) || isspace(c) || c == '+' || c == '-' || c == ',' ||
              c >= 0x80))
            return 0;
    }
    if (letters == 0) return 0;
    g_ascii_lower(key, low, sizeof(low));
    g_trim_inplace(low);
    if (!strcmp(low, "to") || !strcmp(low, "it") || !strcmp(low, "is") ||
        !strcmp(low, "at") || !strcmp(low, "on") || !strcmp(low, "if") ||
        !strcmp(low, "or") || !strcmp(low, "and") || !strcmp(low, "the"))
        return 0;
    for (i = 0; i < n && cu + 1 < sizeof(compact); i++)
        if (key[i] != ' ' && key[i] != '\t') compact[cu++] = key[i];
    compact[cu] = 0;
    if (cu == 1 && (isalnum((unsigned char)compact[0]) || (unsigned char)compact[0] >= 0x80))
        return 1;
    if (strlen(compact) <= 4 && !has_lower)
    {
        for (i = 0; compact[i]; i++)
            if (!isalnum((unsigned char)compact[i]) && (unsigned char)compact[i] < 0x80)
                return 0;
        return 1;
    }
    if (strlen(compact) <= 8 && !strncmp(key, "F", 1) && isdigit((unsigned char)key[1]))
        return 1;
    for (i = 0; i < sizeof(named) / sizeof(named[0]); i++)
        if (!strcmp(low, named[i]))
            return 1;
    /* Title-case key labels like "Numpad 8", "Left Shift", "Player 1" */
    if (g_starts_upper(key) && g_word_count(key) <= 2 && !has_lower)
        return 1;
    if (g_starts_upper(key) && g_word_count(key) <= 2 && has_lower)
    {
        size_t k;
        int ok_title = 1;
        for (k = 0; key[k]; k++)
        {
            if (key[k] >= 'a' && key[k] <= 'z' && k > 0 &&
                key[k - 1] != ' ' && key[k - 1] != '-')
            {
                ok_title = 0;
                break;
            }
        }
        if (ok_title) return 1;
    }
    return 0;
}

static void g_extract_controls_from_text(g_info *gi, const char *text)
{
    char *copy;
    char *p;
    if (!text || !text[0]) return;
    if (!g_ci_strstr(text, "control") && !g_ci_strstr(text, "controle") &&
        !g_ci_strstr(text, "tecla") && !g_ci_strstr(text, "tasti") &&
        !g_ci_strstr(text, "touche") && !g_ci_strstr(text, "taste") &&
        !g_ci_strstr(text, "button") && !g_ci_strstr(text, "key") &&
        !g_ci_strstr(text, "keyboard") && !g_ci_strstr(text, "configur") &&
        !g_ci_strstr(text, "wasd"))
        return;
    copy = g_strdup(text);
    p = copy;
    while (p && *p)
    {
        char line[1024];
        char *nl = strchr(p, '\n');
        size_t l = nl ? (size_t)(nl - p) : strlen(p);
        if (l >= sizeof(line)) l = sizeof(line) - 1;
        memcpy(line, p, l);
        line[l] = 0;
        p = nl ? nl + 1 : NULL;
        g_trim_inplace(line);
        if (!line[0] || line[0] == '#' || line[0] == ';' || strstr(line, "http"))
            continue;
        if (strchr(line, '|'))
        {
            char *p1 = strchr(line, '|');
            char *p2 = p1 ? strchr(p1 + 1, '|') : NULL;
            if (p1 && p2)
            {
                char key[64], act[192];
                *p1 = 0; *p2 = 0;
                snprintf(key, sizeof(key), "%s", p1 + 1);
                snprintf(act, sizeof(act), "%s", p2 + 1);
                g_trim_inplace(key); g_trim_inplace(act);
                if (g_key_looks_valid(key) && g_action_has_control_verb(act))
                    g_info_add_control(gi, key, act);
            }
            continue;
        }
        {
            char *sep = strchr(line, ':');
            char *eq = strchr(line, '=');
            if (!sep || (eq && eq < sep)) sep = eq;
            if (sep)
            {
                char key[128], act[256];
                size_t kl;
                *sep = 0;
                snprintf(key, sizeof(key), "%s", line);
                snprintf(act, sizeof(act), "%s", sep + 1);
                g_trim_inplace(key); g_trim_inplace(act);
                kl = strlen(key);
                if (g_key_looks_valid(key) && act[0] && strlen(act) <= 160 &&
                    !g_is_decorative(key))
                {
                    char testcanon[192];
                    int steps = 0;
                    if (!(g_parse_input_notation(act, &gi->info, testcanon,
                                                 sizeof(testcanon), &steps) &&
                          strlen(act) < 24) &&
                        (g_action_has_control_verb(act) || (kl <= 12 && g_word_count(act) <= 6)))
                    {
                        if (kl == 1) key[0] = (char)toupper((unsigned char)key[0]);
                        g_info_add_control(gi, key, act);
                    }
                }
                continue;
            }
        }
        {
            char *sp = line;
            char key[64], act[256];
            size_t kl = 0;
            while (*sp && !isspace((unsigned char)*sp) && kl + 1 < sizeof(key))
                key[kl++] = *sp++;
            key[kl] = 0;
            while (*sp && isspace((unsigned char)*sp)) sp++;
            snprintf(act, sizeof(act), "%s", sp);
            g_trim_inplace(act);
            if (kl >= 1 && kl <= 12 && act[0] && g_key_looks_valid(key) &&
                g_action_has_control_verb(act) && g_word_count(act) <= 7 &&
                !strchr(key, ':') && !g_is_decorative(key))
            {
                if (kl == 1) key[0] = (char)toupper((unsigned char)key[0]);
                g_info_add_control(gi, key, act);
            }
        }
    }
    free(copy);
}

static void g_add_default_controls(g_info *gi)
{
    g_info_add_control(gi, "A", "Attack");
    g_info_add_control(gi, "A2", "Attack 2");
    g_info_add_control(gi, "A3", "Attack 3");
    g_info_add_control(gi, "A4", "Attack 4");
    g_info_add_control(gi, "J", "Jump");
    g_info_add_control(gi, "S", "Special");
    g_info_add_control(gi, "START", "Start");
}

static void g_collapse_ws(const char *src, char *dst, size_t cap)
{
    size_t u = 0;
    int space = 0;
    const char *p = src ? src : "";
    while (*p && u + 2 < cap)
    {
        if (isspace((unsigned char)*p))
        {
            space = u > 0;
            p++;
            continue;
        }
        if (space) { dst[u++] = ' '; space = 0; }
        dst[u++] = *p++;
    }
    while (u > 0 && dst[u - 1] == ' ') u--;
    dst[u] = 0;
}

static int g_desc_paragraph_bad(const char *p)
{
    char low[1024];
    size_t i;
    for (i = 0; p[i] && i + 1 < sizeof(low); i++)
    {
        unsigned char c = (unsigned char)p[i];
        low[i] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    }
    low[i] = 0;
    g_trim_inplace(low);
    if (strlen(low) < 25) return 1;
    if (!strncmp(low, "update ", 7) || !strncmp(low, "changelog", 9) ||
        !strncmp(low, "changes", 7) || !strncmp(low, "version ", 8) ||
        !strncmp(low, "- fixed", 7) || !strncmp(low, "- added", 7) ||
        !strncmp(low, "* fixed", 7) || !strncmp(low, "fixed ", 6) ||
        !strncmp(low, "readme", 6) || !strncmp(low, "index", 5))
        return 1;
    if (strstr(low, "http://") || strstr(low, "https://") || strstr(low, "www."))
        return 1;
    if (!strncmp(low, "controls", 8) || !strncmp(low, "keyboard", 8) ||
        strstr(low, "bug-fixing update") || strstr(low, "unofficial update") ||
        strstr(low, "update from") || strstr(low, "version history") ||
        strstr(low, "change log") || strstr(low, "changelog"))
        return 1;
    if (!g_word_count(low)) return 1;
    return 0;
}

static void g_extract_description(g_info *gi, g_doc *docs, int doc_count)
{
    int best = -1, best_score = 0, i;
    char *copy, *p;
    char para[1024];

    for (i = 0; i < doc_count; i++)
    {
        const char *name = g_basename(docs[i].display);
        int score = 0;
        if (docs[i].is_image || !docs[i].text || !docs[i].text[0]) continue;
        if (g_ends_with_ci(name, ".ini")) continue;
        if (strstr(name, "translation") || strstr(name, "changelog") ||
            strstr(name, "changes") || strstr(name, "license") || strstr(name, "credits") ||
            strstr(name, "update") || strstr(name, "version") || strstr(name, "controls") ||
            strstr(name, "controles") || strstr(name, "movelist") || strstr(name, "moves"))
            score -= 30;
        if (strstr(name, "readme") || strstr(name, "about") || strstr(name, "acerca") ||
            strstr(name, "description") || strstr(name, "info") || strstr(name, "comment") ||
            strstr(name, "coment") || strstr(name, "manual") || strstr(name, "faq"))
            score += 30;
        if (g_ends_with_ci(name, ".txt")) score += 5;
        if (strstr(name, "howto") || strstr(name, "how_to")) score -= 40;
        if (docs[i].bytes > 80) score += 2;
        if (score > best_score) { best_score = score; best = i; }
    }
    if (best < 0) return;
    copy = g_strdup(docs[best].text);
    if (!copy) return;
    para[0] = 0;
    p = copy;
    while (p && *p)
    {
        char *nl = strchr(p, '\n');
        char *line = p;
        char buf[1024];
        size_t used = 0;
        int lines = 0;
        if (nl) *nl = 0;
        p = nl ? nl + 1 : NULL;
        g_trim_inplace(line);
        if (!line[0] || g_is_decorative(line)) continue;
        if (line[0] == '*' || (line[0] == '=' && line[1] == '='))
            continue;
        if (!g_ends_with_ci(g_basename(docs[best].display), ".md") && line[0] == '#')
            continue;
        if (line[0] == '#' && line[1] == ' ') line += 2;
        buf[0] = 0;
        while (line && *line && lines < 12)
        {
            char tmp[1024];
            size_t n;
            if (g_is_decorative(line)) break;
            snprintf(tmp, sizeof(tmp), "%s", line);
            g_trim_inplace(tmp);
            if (!tmp[0]) break;
            if (strstr(tmp, "http://") || strstr(tmp, "https://") || strstr(tmp, "www."))
            {
                if (used > 0) break;
            }
            else
            {
                n = strlen(tmp);
                if (used + n + 2 < sizeof(buf))
                {
                    if (used) buf[used++] = ' ';
                    memcpy(buf + used, tmp, n + 1);
                    used += n;
                }
            }
            lines++;
            if (!p || !*p) { line = NULL; break; }
            {
                char *nl2 = strchr(p, '\n');
                line = p;
                if (nl2) *nl2 = 0;
                p = nl2 ? nl2 + 1 : NULL;
                g_trim_inplace(line);
                if (!line[0]) break;
            }
        }
        if (buf[0] && !g_desc_paragraph_bad(buf))
        {
            g_utf8_copy(para, sizeof(para), buf, sizeof(para) - 1);
            break;
        }
    }
    if (para[0])
        g_utf8_copy(gi->info.description, sizeof(gi->info.description), para,
                    sizeof(gi->info.description) - 1);
    free(copy);
}

static void g_add_doc_notes(g_info *gi, g_doc *docs, int doc_count)
{
    int i;
    for (i = 0; i < doc_count && gi->info.note_count < 80; i++)
    {
        char excerpt[512];
        if (!docs[i].is_image && !docs[i].text)
        {
            if (docs[i].error[0])
            {
                snprintf(excerpt, sizeof(excerpt), "[skipped: %s]", docs[i].error);
                g_info_add_note(gi, docs[i].display, docs[i].lang, excerpt);
            }
            continue;
        }
        if (docs[i].is_image || !docs[i].text) continue;
        g_collapse_ws(docs[i].text, excerpt, sizeof(excerpt));
        if (!excerpt[0]) continue;
        {
            char cut[400];
            g_utf8_copy(cut, sizeof(cut), excerpt, 300);
            g_info_add_note(gi, docs[i].display, docs[i].lang, cut);
        }
    }
}

/* ======================================================================== */
/* Data folders, images, OCR                                                */
/* ======================================================================== */

typedef struct
{
    char abs_path[1400];
    char prefix[256];
} g_data_root;

static void g_prefix_for_dir(const char *abs, char *prefix, size_t cap)
{
    char norm[1400], parent[1400];
    char base[256];
    snprintf(norm, sizeof(norm), "%s", abs);
    g_slash(norm);
    {
        size_t n = strlen(norm);
        while (n > 1 && norm[n - 1] == '/') norm[--n] = 0;
    }
    g_dirname(norm, parent, sizeof(parent));
    snprintf(base, sizeof(base), "%s", g_basename(norm));
    if (g_ci_equal(g_basename(parent), "_Data"))
        snprintf(prefix, cap, "_Data/%s", base);
    else
        snprintf(prefix, cap, "%s", base);
}

static int g_norm_alnum(const char *s, char *out, size_t cap)
{
    size_t u = 0;
    if (!out || cap == 0) return 0;
    for (; s && *s && u + 1 < cap; s++)
    {
        unsigned char c = (unsigned char)*s;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out[u++] = (char)c;
    }
    out[u] = 0;
    return u > 0;
}

/* Version-spelling normaliser: "V0.67" and "[Ver. 0.67]" both become
 * "v067", so folder/pak names can be compared exactly without fuzzy prefix
 * matches that would attach a folder to a different game/version. */
static int g_norm_ver(const char *s, char *out, size_t cap)
{
    size_t u = 0;
    const char *p = s ? s : "";
    if (!out || cap == 0) return 0;
    while (*p && u + 1 < cap)
    {
        unsigned char c = (unsigned char)*p;
        if ((c == 'v' || c == 'V') &&
            (p[1] == 'e' || p[1] == 'E') &&
            (p[2] == 'r' || p[2] == 'R'))
        {
            int prev_ok = (p == s) || !isalnum((unsigned char)p[-1]);
            const char *q = p + 3;
            while (*q == ' ' || *q == '.' || *q == '\t') q++;
            if (prev_ok && isdigit((unsigned char)*q))
            {
                out[u++] = 'v';
                p = q;
                continue;
            }
        }
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out[u++] = (char)c;
        p++;
    }
    out[u] = 0;
    return u > 0;
}

static void g_mtime_tree_quick(const char *dir, time_t *mtime)
{
    DIR *dp;
    struct dirent *de;
    g_stat_t st;
    if (!dir || !dir[0]) return;
    if (g_stat(dir, &st) == 0 && st.st_mtime > *mtime)
        *mtime = st.st_mtime;
    dp = opendir(dir);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL)
    {
        char path[2000];
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        g_join(path, sizeof(path), dir, de->d_name);
        if (g_stat(path, &st) != 0) continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
        {
            if (g_ci_equal(de->d_name, "logs") || g_ci_equal(de->d_name, ".git"))
                continue;
            g_mtime_tree_quick(path, mtime);
        }
        else if (st.st_mtime > *mtime)
            *mtime = st.st_mtime;
    }
    closedir(dp);
}

static int g_common_prefix_len(const char *a, const char *b)
{
    int n = 0;
    while (*a && *b && *a == *b) { n++; a++; b++; }
    return n;
}

static int g_find_data_roots(const char *source_abs, const char *stem_utf8,
                             int source_is_dir, const char *override,
                             g_data_root *roots, int max)
{
    int count = 0;
    char libdir[1400], stem[512], data_parent[1600], probe[2000];
    char nstem[512];
    (void)source_is_dir;

    if (override && override[0] && g_is_dir(override))
    {
        g_fullpath(override, roots[0].abs_path, sizeof(roots[0].abs_path));
        g_prefix_for_dir(roots[0].abs_path, roots[0].prefix, sizeof(roots[0].prefix));
        return 1;
    }
    g_dirname(source_abs, libdir, sizeof(libdir));
    snprintf(stem, sizeof(stem), "%s", stem_utf8 ? stem_utf8 : "");
    g_norm_ver(stem, nstem, sizeof(nstem));
    g_join(data_parent, sizeof(data_parent), libdir, "_Data");
    if (g_is_dir(data_parent))
    {
        char raw_abs[1400] = "", raw_name[512] = "", norm_abs[1400] = "", norm_name[512] = "";
        int raw_hits = 0, norm_hits = 0;
#ifdef _WIN32
        wchar_t wpat[2100];
        WIN32_FIND_DATAW fd;
        HANDLE h;
        {
            wchar_t wtmp[2048];
            if (MultiByteToWideChar(CP_ACP, 0, data_parent, -1, wtmp, 2048) > 0)
            {
                swprintf(wpat, sizeof(wpat) / sizeof(wpat[0]), L"%ls\\*", wtmp);
                h = FindFirstFileW(wpat, &fd);
                if (h != INVALID_HANDLE_VALUE)
                {
                    do
                    {
                        char uname[1024], shortp[1400], fullp[2000];
                        char nname[512];
                        wchar_t wfull[2048];
                        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
                        g_utf8_from_wide(fd.cFileName, uname, sizeof(uname));
                        swprintf(wfull, sizeof(wfull) / sizeof(wfull[0]), L"%ls\\%ls", wtmp, fd.cFileName);
                        snprintf(fullp, sizeof(fullp), "%s/%s", data_parent, uname);
                        if (g_short_path_wide(wfull, shortp, sizeof(shortp)))
                            snprintf(probe, sizeof(probe), "%s", shortp);
                        else
                            snprintf(probe, sizeof(probe), "%s", fullp);
                        if (g_ci_equal(uname, stem))
                        {
                            raw_hits++;
                            if (raw_hits == 1)
                            {
                                snprintf(raw_abs, sizeof(raw_abs), "%s", probe);
                                snprintf(raw_name, sizeof(raw_name), "%s", uname);
                            }
                            continue;
                        }
                        g_norm_ver(uname, nname, sizeof(nname));
                        if (nstem[0] && !strcmp(nstem, nname))
                        {
                            norm_hits++;
                            if (norm_hits == 1)
                            {
                                snprintf(norm_abs, sizeof(norm_abs), "%s", probe);
                                snprintf(norm_name, sizeof(norm_name), "%s", uname);
                            }
                        }
                    } while (FindNextFileW(h, &fd));
                    FindClose(h);
                }
            }
        }
#else
        DIR *dp = opendir(data_parent);
        struct dirent *de;
        if (dp)
        {
            while ((de = readdir(dp)) != NULL)
            {
                char nname[512];
                if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
                    continue;
                g_join(probe, sizeof(probe), data_parent, de->d_name);
                if (!g_is_dir(probe)) continue;
                if (g_ci_equal(de->d_name, stem))
                {
                    raw_hits++;
                    if (raw_hits == 1)
                    {
                        g_fullpath(probe, raw_abs, sizeof(raw_abs));
                        snprintf(raw_name, sizeof(raw_name), "%s", de->d_name);
                    }
                    continue;
                }
                g_norm_ver(de->d_name, nname, sizeof(nname));
                if (nstem[0] && !strcmp(nstem, nname))
                {
                    norm_hits++;
                    if (norm_hits == 1)
                    {
                        g_fullpath(probe, norm_abs, sizeof(norm_abs));
                        snprintf(norm_name, sizeof(norm_name), "%s", de->d_name);
                    }
                }
            }
            closedir(dp);
        }
#endif
        if (raw_hits == 1 && count < max)
        {
            g_fullpath(raw_abs, roots[count].abs_path, sizeof(roots[count].abs_path));
            snprintf(roots[count].prefix, sizeof(roots[count].prefix), "_Data/%s", raw_name);
            count++;
        }
        else if (raw_hits == 0 && norm_hits == 1 && count < max)
        {
            g_fullpath(norm_abs, roots[count].abs_path, sizeof(roots[count].abs_path));
            snprintf(roots[count].prefix, sizeof(roots[count].prefix), "_Data/%s", norm_name);
            count++;
        }
    }
    g_join(probe, sizeof(probe), libdir, stem);
    if (count == 0 && count < max && g_is_dir(probe))
    {
        char pa[2200], pb[2200];
        int same = 0;
        snprintf(pa, sizeof(pa), "%s", probe);
        snprintf(pb, sizeof(pb), "%s", source_abs);
        g_slash(pa);
        g_slash(pb);
        if (source_is_dir && g_ci_equal(pa, pb)) same = 1;
        if (!same)
        {
            g_fullpath(probe, roots[count].abs_path, sizeof(roots[count].abs_path));
            g_prefix_for_dir(roots[count].abs_path, roots[count].prefix, sizeof(roots[count].prefix));
            count++;
        }
    }
    return count;
}

static int g_loose_data_match(const char *filename, const char *stem)
{
    char nstem[512], nbase[512], base[512];
    const char *dot;
    size_t n;
    int common, minlen;
    if (!g_is_doc_name(filename) && !g_is_image_name(filename))
        return 0;
    snprintf(base, sizeof(base), "%s", filename);
    dot = strrchr(base, '.');
    if (dot && dot != base) base[(size_t)(dot - base)] = 0;
    g_norm_alnum(stem, nstem, sizeof(nstem));
    g_norm_alnum(base, nbase, sizeof(nbase));
    n = strlen(nstem);
    common = g_common_prefix_len(nstem, nbase);
    minlen = (int)n;
    if ((int)strlen(nbase) < minlen) minlen = (int)strlen(nbase);
    return minlen >= 10 && common >= 10 && common * 10 >= minlen * 7;
}

static void g_loose_data_mtime(const char *libdir, const char *stem, time_t *mtime)
{
    char dp_path[1600];
    DIR *dp;
    struct dirent *de;
    g_join(dp_path, sizeof(dp_path), libdir, "_Data");
    dp = opendir(dp_path);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL)
    {
        char path[2200];
        g_stat_t st;
        if (!g_loose_data_match(de->d_name, stem)) continue;
        g_join(path, sizeof(path), dp_path, de->d_name);
        if (g_stat(path, &st) == 0 && (st.st_mode & S_IFMT) != S_IFDIR && st.st_mtime > *mtime)
            *mtime = st.st_mtime;
    }
    closedir(dp);
}

/* FNV-1a 64 over one data file's identity: the path the info shows it by,
 * its size and its mtime.  Little-endian bytes, so the value does not depend
 * on the host. */
static unsigned long long g_data_file_hash(const char *rel, unsigned long long size, long long mtime)
{
    unsigned long long h = 14695981039346656037ULL;
    const unsigned char *p = (const unsigned char *)rel;
    int i;
    do { h = (h ^ *p) * 1099511628211ULL; } while (*p++);
    for (i = 0; i < 8; i++) h = (h ^ (unsigned char)(size >> (8 * i))) * 1099511628211ULL;
    for (i = 0; i < 8; i++) h = (h ^ (unsigned char)((unsigned long long)mtime >> (8 * i))) * 1099511628211ULL;
    return h;
}

/* Same walk as g_mtime_tree_quick (same folders skipped, same mtime result),
 * also summing g_data_file_hash() of every file into *sig.  The sum does not
 * depend on the order the directory is read in.  A removed file takes its
 * hash out of the sum even when it is not the newest one. */
static void g_data_tree_scan(const char *dir, const char *rel, time_t *mtime, unsigned long long *sig)
{
    DIR *dp;
    struct dirent *de;
    g_stat_t st;
    if (!dir || !dir[0]) return;
    if (g_stat(dir, &st) == 0 && st.st_mtime > *mtime)
        *mtime = st.st_mtime;
    dp = opendir(dir);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL)
    {
        char path[2000], child[2200];
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        g_join(path, sizeof(path), dir, de->d_name);
        if (g_stat(path, &st) != 0) continue;
        snprintf(child, sizeof(child), "%s/%s", rel, de->d_name);
        if ((st.st_mode & S_IFMT) == S_IFDIR)
        {
            if (g_ci_equal(de->d_name, "logs") || g_ci_equal(de->d_name, ".git"))
                continue;
            g_data_tree_scan(path, child, mtime, sig);
        }
        else
        {
            if (st.st_mtime > *mtime)
                *mtime = st.st_mtime;
            *sig += g_data_file_hash(child, (unsigned long long)st.st_size, (long long)st.st_mtime);
        }
    }
    closedir(dp);
}

/* The loose files g_loose_data_mtime() looks at, for g_data_tree_scan(). */
static void g_loose_data_sig(const char *libdir, const char *stem, unsigned long long *sig)
{
    char dp_path[1600];
    DIR *dp;
    struct dirent *de;
    g_join(dp_path, sizeof(dp_path), libdir, "_Data");
    dp = opendir(dp_path);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL)
    {
        char path[2200], rel[2200];
        g_stat_t st;
        if (!g_loose_data_match(de->d_name, stem)) continue;
        g_join(path, sizeof(path), dp_path, de->d_name);
        if (g_stat(path, &st) != 0 || (st.st_mode & S_IFMT) == S_IFDIR) continue;
        snprintf(rel, sizeof(rel), "_Data/%s", de->d_name);
        *sig += g_data_file_hash(rel, (unsigned long long)st.st_size, (long long)st.st_mtime);
    }
    closedir(dp);
}

static void g_scan_loose_data(const char *libdir, const char *stem, const char *exe_dir,
                              g_doc_list *docs, g_img_list *images, time_t *mtime)
{
    char dp_path[1600];
    DIR *dp;
    struct dirent *de;
    (void)stem;
    g_join(dp_path, sizeof(dp_path), libdir, "_Data");
    dp = opendir(dp_path);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL)
    {
        char path[2200], display[2000];
        g_stat_t st;
        if (!g_loose_data_match(de->d_name, stem)) continue;
        g_join(path, sizeof(path), dp_path, de->d_name);
        if (g_stat(path, &st) != 0 || (st.st_mode & S_IFMT) == S_IFDIR) continue;
        if (st.st_mtime > *mtime) *mtime = st.st_mtime;
        snprintf(display, sizeof(display), "_Data/%s", de->d_name);
        if (g_is_doc_name(de->d_name))
        {
            char reason[256] = "";
            int is_doc = 1;
            char *text = g_load_document_file(path, exe_dir, &is_doc, reason, sizeof(reason));
            if (text)
            {
                const char *lang = g_detect_lang(text);
                g_doc_list_add(docs, display, text, lang, -1, 0, (int)st.st_size);
            }
            else if (is_doc && reason[0])
            {
                g_doc_list_add(docs, display, NULL, "en", -1, 0, (int)st.st_size);
                if (docs->count > 0)
                    snprintf(docs->items[docs->count - 1].error,
                             sizeof(docs->items[docs->count - 1].error),
                             "%s", reason);
            }
        }
        else if (g_is_image_name(de->d_name))
            g_img_list_add(images, display, path, de->d_name, 0, -1);
    }
    closedir(dp);
}

static int g_pak_image_candidate(const char *rel)
{
    char lower[1200], base[256];
    const char *b;
    snprintf(lower, sizeof(lower), "%s", rel);
    g_lower_slash(lower);
    if (!g_is_image_name(lower)) return 0;
    if (strstr(lower, "/chars/") || strstr(lower, "/enems/") || strstr(lower, "/items/") ||
        strstr(lower, "/bgs/") || strstr(lower, "/obeditor") || strstr(lower, "/sprites/"))
        return 0;
    b = g_basename(lower);
    snprintf(base, sizeof(base), "%s", b);
    if (strstr(base, "howto") || strstr(base, "how_to") || strstr(base, "move_list") ||
        strstr(base, "moves_list") || strstr(base, "movelist") || strstr(base, "moveset") ||
        strstr(base, "tutorial_moves") || strstr(base, "command") ||
        strstr(base, "como_se_juega") || strstr(base, "como se juega"))
        return 1;
    if (strstr(base, "move") &&
        (strstr(lower, "/scenes") || strstr(lower, "/scene") ||
         strstr(lower, "/howto") || strstr(lower, "/tutorial") || strstr(lower, "/menu")))
        return 1;
    return 0;
}

static int g_has_movelist_hint_text(const char *low)
{
    return strstr(low, "movelist") || strstr(low, "move_list") ||
           strstr(low, "moves_list") || strstr(low, "moveset") ||
           strstr(low, "move list") || strstr(low, "command") ||
           strstr(low, "special_moves") || strstr(low, "special moves") ||
           strstr(low, "howto") || strstr(low, "how_to") ||
           strstr(low, "how to") || strstr(low, "como se juega") ||
           strstr(low, "como_se_juega") || strstr(low, "como jugar") ||
           strstr(low, "como_jugar") || strstr(low, "c\xC3\xB3mo se juega") ||
           strstr(low, "controles") || strstr(low, "controlli") ||
           strstr(low, "steuerung") || strstr(low, "tutorial_moves") ||
           strstr(low, "movimientos") || strstr(low, "movimento") ||
           strstr(low, "movimentos") || strstr(low, "movimenti") ||
           strstr(low, "mosse") || strstr(low, "comandi");
}

static void g_classify_hint(const char *display, char *kind, size_t cap)
{
    char low[1400];
    snprintf(low, sizeof(low), "%s", display ? display : "");
    g_lower_slash(low);
    snprintf(kind, cap, "other");
    if (g_has_movelist_hint_text(low))
    {
        snprintf(kind, cap, "movelist");
        return;
    }
    if (strstr(low, "cover") || strstr(low, "box art") || strstr(low, "box_art") ||
        strstr(low, "boxart") || strstr(low, "poster") || strstr(low, "banner") ||
        strstr(low, "title") || strstr(low, "logo") || strstr(low, "front") ||
        strstr(low, "folder.jpg") || strstr(low, "cartridge") || strstr(low, "promotional"))
    {
        snprintf(kind, cap, "cover");
        return;
    }
}

static int g_is_ocr_movelist_hint(const char *display)
{
    char low[1400];
    snprintf(low, sizeof(low), "%s", display ? display : "");
    g_lower_slash(low);
    return g_has_movelist_hint_text(low);
}

static int g_has_movelist_filename(const char *display)
{
    char low[1400];
    snprintf(low, sizeof(low), "%s", display ? display : "");
    g_lower_slash(low);
    return strstr(low, "move") || strstr(low, "special") || strstr(low, "command") ||
           strstr(low, "howto") || strstr(low, "how_to") || strstr(low, "combo") ||
           strstr(low, "golpe") || strstr(low, "comando") ||
           strstr(low, "movimiento") || strstr(low, "movimenti") ||
           strstr(low, "mosse") || strstr(low, "movilist");
}

static int g_is_movelist_only_filename(const char *display)
{
    char low[1400];
    snprintf(low, sizeof(low), "%s", display ? display : "");
    g_lower_slash(low);
    return strstr(low, "movelist") || strstr(low, "moves_list") ||
           strstr(low, "move_list") || strstr(low, "movimientos") ||
           strstr(low, "movimenti") || strstr(low, "mosse");
}

static int g_doc_mentions_movelist(const char *text)
{
    char low[16384];
    size_t i;
    if (!text) return 0;
    for (i = 0; text[i] && i + 1 < sizeof(low); i++)
    {
        unsigned char c = (unsigned char)text[i];
        low[i] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    }
    low[i] = 0;
    return strstr(low, "movelist") || strstr(low, "move list") ||
           strstr(low, "moves list") || strstr(low, "special moves") ||
           strstr(low, "special attacks") || strstr(low, "command list") ||
           strstr(low, "personal command") || strstr(low, "character movelist") ||
           strstr(low, "lista de movimientos") || strstr(low, "comandos") ||
           strstr(low, "golpes") || strstr(low, "moveset") ||
           strstr(low, "mosse") || strstr(low, "comandi") ||
           strstr(low, "movimientos") || strstr(low, "movimenti");
}

/* Art/site/screenshot assets that must not be OCR-attempted. */
static int g_image_asset_skip(const char *display, const char *kind)
{
    char low[1400], base[256];
    snprintf(low, sizeof(low), "%s", display ? display : "");
    g_lower_slash(low);
    snprintf(base, sizeof(base), "%s", g_basename(low));
    if (kind && !strcmp(kind, "cover")) return 1;
    if (strstr(low, "/images/chars/") || strstr(low, "/images/helpers/") ||
        strstr(low, "/images/brand/") || strstr(low, "/css/") ||
        strstr(low, "/screenshots/") || strstr(low, "/screenshot") ||
        strstr(low, "/bwidow/") || strstr(low, "/hawkeye/"))
        return 1;
    if (!strncmp(base, "arrow", 5) || strstr(base, "arrow_") ||
        !strncmp(base, "bg", 2) || strstr(base, "background"))
        return 1;
    if (strstr(base, "logo") || strstr(base, "banner") || strstr(base, "poster") ||
        strstr(base, "cage-small") || !strcmp(base, "h2.gif") ||
        !strcmp(base, "new.gif") || strstr(base, "black-bg") ||
        !strncmp(base, "arcaders-", 9))
        return 1;
    if (strstr(low, "controls-clafan.png")) return 0;
    return 0;
}

/* ======================================================================== */
/* Character / move matching                                                */
/* ======================================================================== */

static int g_levenshtein(const char *a, const char *b)
{
    int la = (int)strlen(a), lb = (int)strlen(b), i, j;
    int *prev, *cur, res;
    if (la == 0) return lb;
    if (lb == 0) return la;
    if (la > 128) la = 128;
    if (lb > 128) lb = 128;
    prev = (int *)malloc((size_t)(lb + 1) * sizeof(int));
    cur = (int *)malloc((size_t)(lb + 1) * sizeof(int));
    if (!prev || !cur) { free(prev); free(cur); return 999; }
    for (j = 0; j <= lb; j++) prev[j] = j;
    for (i = 1; i <= la; i++)
    {
        cur[0] = i;
        for (j = 1; j <= lb; j++)
        {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int v = prev[j] + 1;
            if (cur[j - 1] + 1 < v) v = cur[j - 1] + 1;
            if (prev[j - 1] + cost < v) v = prev[j - 1] + cost;
            cur[j] = v;
        }
        { int *t = prev; prev = cur; cur = t; }
    }
    res = prev[lb];
    free(prev);
    free(cur);
    return res;
}

static double g_name_similarity(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    int dist;
    if (!la || !lb) return 0.0;
    if (!strcmp(a, b)) return 1.0;
    if (la >= 4 && lb >= 4 && (strstr(a, b) || strstr(b, a)))
        return 0.88;
    dist = g_levenshtein(a, b);
    {
        size_t mx = la > lb ? la : lb;
        double sim = 1.0 - (double)dist / (double)mx;
        return sim >= 0.80 ? sim * 0.92 : 0.0;
    }
}

static double g_heading_similarity(const char *heading, const char *key)
{
    double best = 0.0;
    char h[256], tmp[256];
    char *p1, *p2;
    snprintf(h, sizeof(h), "%s", heading ? heading : "");
    g_trim_inplace(h);
    {
        size_t n = strlen(h);
        while (n > 0 && (h[n - 1] == ':' || h[n - 1] == '*' || h[n - 1] == ' '))
            h[--n] = 0;
    }
    g_norm_alnum(h, tmp, sizeof(tmp));
    best = g_name_similarity(tmp, key);
    /* words inside the heading (handles "Name (Alias)" and long titles) */
    {
        char work[256], *w, *save = NULL;
        snprintf(work, sizeof(work), "%s", h);
        for (w = strtok_r(work, " \t()[]{}:,-/", &save); w;
             w = strtok_r(NULL, " \t()[]{}:,-/", &save))
        {
            char wn[128];
            if (!g_norm_alnum(w, wn, sizeof(wn))) continue;
            if (strlen(wn) >= 3)
            {
                double s = g_name_similarity(wn, key);
                if (s > best) best = s;
            }
        }
    }
    if ((p1 = strchr(h, '(')) != NULL && (p2 = strchr(p1 + 1, ')')) != NULL)
    {
        char inside[256];
        size_t n = (size_t)(p2 - p1 - 1);
        if (n >= sizeof(inside)) n = sizeof(inside) - 1;
        memcpy(inside, p1 + 1, n);
        inside[n] = 0;
        g_norm_alnum(inside, tmp, sizeof(tmp));
        {
            double si = g_name_similarity(tmp, key);
            if (si > best) best = si;
        }
        if (best >= 0.95) return best;
    }
    return best;
}

static int g_match_character(const gi_info *info, const char *hint, double *score_out)
{
    int i, best_i = -1;
    double best = 0.0;
    char alias[256], nkey[128];
    if (score_out) *score_out = 0.0;
    if (!info || !hint || !hint[0]) return -1;
    for (i = 0; i < info->char_count; i++)
    {
        const gi_character *ch = &info->characters[i];
        double s = 0.0, t;
        if (!strcmp(ch->id, "general")) continue;
        g_norm_alnum(ch->id, nkey, sizeof(nkey));
        t = g_heading_similarity(hint, nkey); if (t > s) s = t;
        g_norm_alnum(ch->name, nkey, sizeof(nkey));
        t = g_heading_similarity(hint, nkey); if (t > s) s = t;
        {
            const char *base = g_basename(ch->model_path);
            const char *dot = strrchr(base, '.');
            size_t n = dot && dot != base ? (size_t)(dot - base) : strlen(base);
            if (n >= sizeof(alias)) n = sizeof(alias) - 1;
            memcpy(alias, base, n);
            alias[n] = 0;
            g_norm_alnum(alias, nkey, sizeof(nkey));
            t = g_heading_similarity(hint, nkey); if (t > s) s = t;
        }
        if (s > best) { best = s; best_i = i; }
    }
    if (score_out) *score_out = best;
    return best >= 0.72 ? best_i : -1;
}

static int g_move_is_pak_origin(const gi_move *m)
{
    if (!m) return 0;
    if (!strncmp(m->id, "doc:", 4)) return 0;
    return !strcmp(m->source, "pak") || strstr(m->source, "+pak") != NULL;
}

static int g_move_input_matches(const gi_move *m, const char *match_key)
{
    char key[256];
    g_match_key(m->input, key, sizeof(key));
    return !strcmp(key, match_key);
}

static gi_character *g_get_general_char(gi_info *info)
{
    int i;
    for (i = 0; i < info->char_count; i++)
        if (!strcmp(info->characters[i].id, "general"))
            return &info->characters[i];
    {
        gi_character *ch = g_info_add_char_into(info);
        if (!ch) return NULL;
        snprintf(ch->id, sizeof(ch->id), "general");
        snprintf(ch->name, sizeof(ch->name), "General");
        ch->model_path[0] = 0;
        return ch;
    }
}

static gi_move *g_add_doc_move_unmatched(gi_info *info, int char_index, const g_doc_move *dm,
                                         int *doc_counter, int ocr_low)
{
    gi_character *ch;
    gi_move *m;
    char id[64], label[192];
    double conf;
    if (char_index >= 0 && char_index < info->char_count)
        ch = &info->characters[char_index];
    else
        ch = g_get_general_char(info);
    if (!ch) return NULL;
    (*doc_counter)++;
    snprintf(id, sizeof(id), "doc:%d", *doc_counter);
    m = g_char_add_move(ch);
    memset(m, 0, sizeof(*m));
    snprintf(m->id, sizeof(m->id), "%s", id);
    m->has_name = 1;
    g_utf8_copy(m->name, sizeof(m->name), dm->name, sizeof(m->name) - 1);
    if (dm->has_input)
        mi_auto_label(id, dm->input_display, label, sizeof(label));
    else
        g_utf8_copy(label, sizeof(label), dm->name, sizeof(label) - 1);
    g_utf8_copy(m->auto_label, sizeof(m->auto_label), label, sizeof(m->auto_label) - 1);
    g_utf8_copy(m->input, sizeof(m->input), dm->input, sizeof(m->input) - 1);
    g_utf8_copy(m->input_display, sizeof(m->input_display), dm->input_display,
                sizeof(m->input_display) - 1);
    snprintf(m->source, sizeof(m->source), "%s", dm->source_kind == 0 ? "txt" : "image");
    g_utf8_copy(m->source_file, sizeof(m->source_file), dm->file, sizeof(m->source_file) - 1);
    if (dm->source_kind == 0)
        conf = dm->has_input ? 0.45 : 0.35;
    else
        conf = dm->has_input ? 0.40 : 0.28;
    if (ocr_low) conf -= 0.05;
    if (conf < 0.05) conf = 0.05;
    if (conf > 0.59) conf = 0.59;
    m->confidence = conf;
    m->needs_check = 1;
    return m;
}

static void g_apply_doc_moves(gi_info *info, g_doc_move_list *dms, int *doc_counter,
                              int *doc_matches, int *doc_unmatched)
{
    int k;
    for (k = 0; k < dms->count; k++)
    {
        const g_doc_move *dm = &dms->items[k];
        char mkey[256];
        int ci = -1, inferred = 0, match_count = 0, i, j;
        double hint_score = 0.0;

        if (!dm->name[0]) continue;
        g_match_key(dm->input, mkey, sizeof(mkey));
        if (!dm->has_input && dm->source_kind == 1)
            continue;
        if (dm->char_hint[0])
            ci = g_match_character(info, dm->char_hint, &hint_score);
        if (ci < 0 && dm->has_input && mkey[0])
        {
            int chars_with = 0, only_ci = -1;
            for (i = 0; i < info->char_count; i++)
            {
                int has = 0;
                if (!strcmp(info->characters[i].id, "general")) continue;
                for (j = 0; j < info->characters[i].move_count; j++)
                    if (g_move_is_pak_origin(&info->characters[i].moves[j]) &&
                        g_move_input_matches(&info->characters[i].moves[j], mkey))
                    { has = 1; break; }
                if (has) { chars_with++; only_ci = i; }
            }
            if (chars_with == 1)
            {
                ci = only_ci;
                inferred = 1;
            }
            else if (info->char_count == 1)
            {
                ci = 0;
                inferred = 1;
            }
        }
        if (ci >= 0 && dm->has_input && mkey[0])
        {
            gi_character *ch = &info->characters[ci];
            int first = -1;
            match_count = 0;
            for (j = 0; j < ch->move_count; j++)
            {
                if (g_move_is_pak_origin(&ch->moves[j]) &&
                    g_move_input_matches(&ch->moves[j], mkey))
                {
                    if (first < 0) first = j;
                    match_count++;
                }
            }
            if (match_count == 1)
            {
                gi_move *m = &ch->moves[first];
                double conf = dm->base_conf;
                if (dm->char_hint[0] && hint_score < 0.9) conf -= 0.08;
                if (inferred) conf -= 0.15;
                if (dm->ocr_low) conf -= 0.10;
                if (conf < 0.05) conf = 0.05;
                if (conf > 0.99) conf = 0.99;
                if (m->has_name)
                {
                    if (g_ci_equal(m->name, dm->name))
                    {
                        if (conf > m->confidence)
                        {
                            m->confidence = conf;
                            snprintf(m->source, sizeof(m->source), "%s+pak",
                                     dm->source_kind == 0 ? "txt" : "image");
                            g_utf8_copy(m->source_file, sizeof(m->source_file), dm->file,
                                        sizeof(m->source_file) - 1);
                        }
                    }
                    else
                    {
                        if (conf > m->confidence)
                        {
                            char oldname[256];
                            snprintf(oldname, sizeof(oldname), "%s", m->name);
                            g_utf8_copy(m->name, sizeof(m->name), dm->name, sizeof(m->name) - 1);
                            m->confidence = conf;
                            snprintf(m->source, sizeof(m->source), "%s+pak",
                                     dm->source_kind == 0 ? "txt" : "image");
                            g_utf8_copy(m->source_file, sizeof(m->source_file), dm->file,
                                        sizeof(m->source_file) - 1);
                            {
                                g_doc_move extra = *dm;
                                snprintf(extra.name, sizeof(extra.name), "%s", oldname);
                                g_add_doc_move_unmatched(info, ci, &extra, doc_counter, dm->ocr_low);
                                (*doc_unmatched)++;
                            }
                        }
                        else
                        {
                            g_add_doc_move_unmatched(info, ci, dm, doc_counter, dm->ocr_low);
                            (*doc_unmatched)++;
                        }
                        m->needs_check = 1;
                    }
                }
                else
                {
                    m->has_name = 1;
                    g_utf8_copy(m->name, sizeof(m->name), dm->name, sizeof(m->name) - 1);
                    snprintf(m->source, sizeof(m->source), "%s+pak",
                             dm->source_kind == 0 ? "txt" : "image");
                    g_utf8_copy(m->source_file, sizeof(m->source_file), dm->file,
                                sizeof(m->source_file) - 1);
                    m->confidence = conf;
                    m->needs_check = conf < 0.6 ? 1 : 0;
                }
                (*doc_matches)++;
                continue;
            }
            if (match_count > 1)
            {
                /* ambiguous input sequence: keep the documented move as
                 * doc:N and flag the candidate pak moves for checking */
                for (j = 0; j < ch->move_count; j++)
                    if (g_move_is_pak_origin(&ch->moves[j]) &&
                        g_move_input_matches(&ch->moves[j], mkey))
                        ch->moves[j].needs_check = 1;
                g_add_doc_move_unmatched(info, ci, dm, doc_counter, dm->ocr_low);
                (*doc_unmatched)++;
                continue;
            }
            g_add_doc_move_unmatched(info, ci, dm, doc_counter, dm->ocr_low);
            (*doc_unmatched)++;
        }
        else
        {
            g_add_doc_move_unmatched(info, ci, dm, doc_counter, dm->ocr_low);
            (*doc_unmatched)++;
        }
    }
}

/* ======================================================================== */
/* JSON output                                                              */
/* ======================================================================== */

static void g_json_str(FILE *f, const char *s)
{
    ob_json_write(f, s, OB_JSON_NRT);
}

static int g_write_info_json(const char *path, const gi_info *info)
{
    char tmp[2000];
    FILE *f;
    int i, j;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return 0;
    fputs("{\n", f);
    fprintf(f, "  \"schema\": %d,\n", info->schema ? info->schema : 1);
    fputs("  \"game\": ", f); g_json_str(f, info->game); fputs(",\n", f);
    fputs("  \"pak_sha256\": ", f); g_json_str(f, info->pak_sha256); fputs(",\n", f);
    fputs("  \"generated\": ", f); g_json_str(f, info->generated); fputs(",\n", f);
    fputs("  \"description\": ", f); g_json_str(f, info->description); fputs(",\n", f);
    fputs("  \"controls\": [", f);
    for (i = 0; i < info->control_count; i++)
    {
        fputs(i ? ",\n    {" : "\n    {", f);
        fputs("\"button\": ", f); g_json_str(f, info->controls[i].button);
        fputs(", \"action\": ", f); g_json_str(f, info->controls[i].action);
        fputc('}', f);
    }
    fputs(info->control_count ? "\n  ],\n" : "],\n", f);
    fputs("  \"characters\": [", f);
    for (i = 0; i < info->char_count; i++)
    {
        const gi_character *ch = &info->characters[i];
        fputs(i ? ",\n    {\n" : "\n    {\n", f);
        fputs("      \"id\": ", f); g_json_str(f, ch->id); fputs(",\n", f);
        fputs("      \"name\": ", f); g_json_str(f, ch->name); fputs(",\n", f);
        fputs("      \"model_path\": ", f); g_json_str(f, ch->model_path); fputs(",\n", f);
        fputs("      \"moves\": [", f);
        for (j = 0; j < ch->move_count; j++)
        {
            const gi_move *m = &ch->moves[j];
            fputs(j ? ",\n        {\n" : "\n        {\n", f);
            fputs("          \"id\": ", f); g_json_str(f, m->id); fputs(",\n", f);
            fputs("          \"name\": ", f);
            if (m->has_name) g_json_str(f, m->name); else fputs("null", f);
            fputs(",\n          \"auto_label\": ", f); g_json_str(f, m->auto_label);
            fputs(",\n          \"input\": ", f); g_json_str(f, m->input);
            fputs(",\n          \"input_display\": ", f); g_json_str(f, m->input_display);
            fputs(",\n          \"source\": ", f); g_json_str(f, m->source);
            fputs(",\n          \"source_file\": ", f); g_json_str(f, m->source_file);
            fprintf(f, ",\n          \"confidence\": %.2f,\n", m->confidence);
            fprintf(f, "          \"needs_check\": %s\n        }", m->needs_check ? "true" : "false");
        }
        fputs(ch->move_count ? "\n      ]\n    }" : "]\n    }", f);
    }
    fputs(info->char_count ? "\n  ],\n" : "],\n", f);
    fputs("  \"images\": [", f);
    for (i = 0; i < info->image_count; i++)
    {
        fputs(i ? ",\n    {" : "\n    {", f);
        fputs("\"file\": ", f); g_json_str(f, info->images[i].file);
        fputs(", \"kind\": ", f); g_json_str(f, info->images[i].kind);
        fputc('}', f);
    }
    fputs(info->image_count ? "\n  ],\n" : "],\n", f);
    fputs("  \"notes\": [", f);
    for (i = 0; i < info->note_count; i++)
    {
        fputs(i ? ",\n    {" : "\n    {", f);
        fputs("\"file\": ", f); g_json_str(f, info->notes[i].file);
        fputs(", \"lang\": ", f); g_json_str(f, info->notes[i].lang);
        fputs(", \"excerpt\": ", f); g_json_str(f, info->notes[i].excerpt);
        fputc('}', f);
    }
    fputs(info->note_count ? "\n  ]\n" : "]\n", f);
    fputs("}\n", f);
    if (fclose(f) != 0) return 0;
    remove(path);
    if (rename(tmp, path) != 0)
    {
        remove(tmp);
        return 0;
    }
    return 1;
}

/* ======================================================================== */
/* Cache metadata + stats                                                   */
/* ======================================================================== */

typedef struct
{
    int valid;
    char sha[65];
    unsigned long long pak_size;
    long long pak_mtime;
    long long pak_ctime;            /* change time; valid only when has_ctime */
    int has_ctime;
    long long data_mtime;
    int ocr_images;
    int ocr_frames;
    int ocr_ok_frames;
    unsigned long long reviewed;    /* gi_reviewed_hash() last applied */
    unsigned long long data_dirs;   /* g_data_dirs_hash(), 0 = not recorded */
    unsigned long long data_sig;    /* g_data_sig(), 0 = not recorded */
} g_meta;

typedef struct
{
    int cached;
    int chars;
    int moves;
    int named_total;
    int named_txt;
    int named_image;
    int matched_pak;
    int doc_unmatched;
    int needs_check;
    int images;
    int movelist_images;
    int ocr_images;
    int ocr_frames;
    int ocr_ok_frames;
    int notes;
    double seconds;
    char error[256];
} g_result;

static const char *g_meta_find_str(const char *text, const char *key, char *out, size_t cap)
{
    char pat[128];
    const char *p;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(text, pat);
    if (!p) return NULL;
    p = strchr(p + strlen(pat), ':');
    if (!p) return NULL;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p == '"')
    {
        size_t u = 0;
        p++;
        while (*p && *p != '"' && u + 1 < cap) out[u++] = *p++;
        out[u] = 0;
        return out;
    }
    else
    {
        size_t u = 0;
        while (*p && (isdigit((unsigned char)*p) || *p == '-') && u + 1 < cap)
            out[u++] = *p++;
        out[u] = 0;
        return out;
    }
}

static void g_meta_load(const char *path, g_meta *meta)
{
    char *text;
    char tmp[128];
    memset(meta, 0, sizeof(*meta));
    text = g_read_file(path, NULL);
    if (!text) return;
    if (g_meta_find_str(text, "pak_sha256", meta->sha, sizeof(meta->sha)))
    {
        meta->valid = meta->sha[0] != 0;
        if (g_meta_find_str(text, "pak_size", tmp, sizeof(tmp))) meta->pak_size = strtoull(tmp, NULL, 10);
        if (g_meta_find_str(text, "pak_mtime", tmp, sizeof(tmp))) meta->pak_mtime = strtoll(tmp, NULL, 10);
        if (g_meta_find_str(text, "pak_ctime", tmp, sizeof(tmp)))
        {
            meta->pak_ctime = strtoll(tmp, NULL, 10);
            meta->has_ctime = 1;
        }
        if (g_meta_find_str(text, "data_mtime", tmp, sizeof(tmp))) meta->data_mtime = strtoll(tmp, NULL, 10);
        if (g_meta_find_str(text, "ocr_images", tmp, sizeof(tmp))) meta->ocr_images = atoi(tmp);
        if (g_meta_find_str(text, "ocr_frames", tmp, sizeof(tmp))) meta->ocr_frames = atoi(tmp);
        if (g_meta_find_str(text, "ocr_ok_frames", tmp, sizeof(tmp))) meta->ocr_ok_frames = atoi(tmp);
        if (g_meta_find_str(text, "reviewed", tmp, sizeof(tmp))) meta->reviewed = strtoull(tmp, NULL, 10);
        if (g_meta_find_str(text, "data_dirs", tmp, sizeof(tmp))) meta->data_dirs = strtoull(tmp, NULL, 10);
        if (g_meta_find_str(text, "data_sig", tmp, sizeof(tmp))) meta->data_sig = strtoull(tmp, NULL, 10);
    }
    free(text);
}

static int g_info_is_hand_written(const char *path)
{
    char head[4096], sha[80];
    size_t n;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    n = fread(head, 1, sizeof(head) - 1, f);
    fclose(f);
    head[n] = 0;
    return g_meta_find_str(head, "pak_sha256", sha, sizeof(sha)) && !sha[0];
}

static int g_meta_write(const char *path, const g_meta *meta)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "{\"pak_sha256\":\"%s\",\"pak_size\":%llu,\"pak_mtime\":%lld,"
               "\"data_mtime\":%lld,\"ocr_images\":%d,\"ocr_frames\":%d,\"ocr_ok_frames\":%d",
            meta->sha, meta->pak_size, meta->pak_mtime, meta->data_mtime,
            meta->ocr_images, meta->ocr_frames, meta->ocr_ok_frames);
    if (meta->has_ctime)
        fprintf(f, ",\"pak_ctime\":%lld", meta->pak_ctime);
    if (meta->reviewed)
        fprintf(f, ",\"reviewed\":%llu", meta->reviewed);
    if (meta->data_dirs)
        fprintf(f, ",\"data_dirs\":%llu", meta->data_dirs);
    if (meta->data_sig)
        fprintf(f, ",\"data_sig\":%llu", meta->data_sig);
    fputs("}\n", f);
    return fclose(f) == 0;
}

/* FNV-1a 64 of the data folders in use: their number and their names as the
 * .info.json paths show them.  A renamed folder keeps its files' times, so
 * data_mtime alone does not see it. */
static unsigned long long g_data_dirs_hash(const g_data_root *roots, int count)
{
    unsigned long long h = 14695981039346656037ULL;
    int i;
    h = (h ^ (unsigned)count) * 1099511628211ULL;
    for (i = 0; i < count; i++)
    {
        const unsigned char *p = (const unsigned char *)roots[i].prefix;
        do { h = (h ^ *p) * 1099511628211ULL; } while (*p++);
    }
    return h ? h : 1;
}

/* 0 = path is not inside a _Data/<folder>/ (pak entry, file lying directly
 * in _Data, other folder), 1 = that folder is in use, -1 = it is not. */
static int g_data_path_state(const char *path, const g_data_root *roots, int count)
{
    const char *end;
    size_t n;
    int i;
    if (strncmp(path, "_Data/", 6) != 0) return 0;
    end = strchr(path + 6, '/');
    if (!end) return 0;
    n = (size_t)(end - path);
    for (i = 0; i < count; i++)
        if (strlen(roots[i].prefix) == n && !memcmp(roots[i].prefix, path, n))
            return 1;
    return -1;
}

/* For cache files written before "data_dirs" existed: do the _Data paths in
 * the cached info still name a folder in use?  Images and notes list what was
 * scanned.  Move sources are only looked at when those say nothing, because
 * reviewed names carry paths of their own that a rebuild would not change. */
static int g_cached_paths_ok(const gi_info *info, const g_data_root *roots, int count)
{
    int i, j, state, seen = 0;
    for (i = 0; i < info->image_count; i++)
    {
        state = g_data_path_state(info->images[i].file, roots, count);
        if (state < 0) return 0;
        seen |= state;
    }
    for (i = 0; i < info->note_count; i++)
    {
        state = g_data_path_state(info->notes[i].file, roots, count);
        if (state < 0) return 0;
        seen |= state;
    }
    if (seen) return 1;
    for (i = 0; i < info->char_count; i++)
        for (j = 0; j < info->characters[i].move_count; j++)
            if (g_data_path_state(info->characters[i].moves[j].source_file, roots, count) < 0)
                return 0;
    return 1;
}

static void g_count_info(const gi_info *info, g_result *res)
{
    int i, j;
    memset(res, 0, sizeof(*res));
    res->images = info->image_count;
    res->notes = info->note_count;
    for (i = 0; i < info->char_count; i++)
    {
        const gi_character *ch = &info->characters[i];
        if (strcmp(ch->id, "general") != 0)
            res->chars++;
        for (j = 0; j < ch->move_count; j++)
        {
            const gi_move *m = &ch->moves[j];
            res->moves++;
            if (m->needs_check) res->needs_check++;
            if (!strncmp(m->id, "doc:", 4)) res->doc_unmatched++;
            if (m->has_name)
            {
                res->named_total++;
                if (strstr(m->source, "txt")) res->named_txt++;
                if (strstr(m->source, "image")) res->named_image++;
                if (strstr(m->source, "+pak")) res->matched_pak++;
            }
        }
    }
    for (i = 0; i < info->image_count; i++)
        if (!strcmp(info->images[i].kind, "movelist"))
            res->movelist_images++;
}

static void g_csv_field(FILE *f, const char *s)
{
    int quote = 0;
    const char *p;
    for (p = s ? s : ""; *p; p++)
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') { quote = 1; break; }
    if (!quote) { fputs(s ? s : "", f); return; }
    fputc('"', f);
    for (p = s ? s : ""; *p; p++)
    {
        if (*p == '"') fputc('"', f);
        fputc(*p, f);
    }
    fputc('"', f);
}

static void g_stats_append(const char *csv, const char *game, const char *key,
                           int status_ok, const g_result *r)
{
    FILE *f;
    long size = 0;
    if (!csv || !csv[0]) return;
    f = fopen(csv, "rb");
    if (f) { fseek(f, 0, SEEK_END); size = ftell(f); fclose(f); }
    f = fopen(csv, "ab");
    if (!f) return;
    if (size == 0)
        fputs("game,cache_key,status,cached,characters,moves,named_total,named_txt,"
              "named_image,matched_pak,doc_unmatched,needs_check,images,movelist_images,"
              "ocr_images,ocr_frames,ocr_ok_frames,notes,seconds,reason\n", f);
    g_csv_field(f, game);
    fputs(",", f); g_csv_field(f, key);
    fputs(",", f); g_csv_field(f, status_ok ? "ok" : "failed");
    fprintf(f, ",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,",
            r->cached, r->chars, r->moves, r->named_total, r->named_txt,
            r->named_image, r->matched_pak, r->doc_unmatched, r->needs_check,
            r->images, r->movelist_images, r->ocr_images, r->ocr_frames,
            r->ocr_ok_frames, r->notes, r->seconds);
    g_csv_field(f, r->error);
    fputs("\n", f);
    fclose(f);
}

static void g_iso_time(char *out, size_t cap)
{
    time_t now = time(NULL);
    struct tm *tmv = gmtime(&now);
    strftime(out, cap, "%Y-%m-%dT%H:%M:%SZ", tmv ? tmv : gmtime(&now));
}

static void g_doc_list_clear(g_doc_list *l)
{
    int i;
    for (i = 0; i < l->count; i++) free(l->items[i].text);
    free(l->items);
    memset(l, 0, sizeof(*l));
}

static void g_img_list_clear(g_img_list *l)
{
    free(l->items);
    memset(l, 0, sizeof(*l));
}

static void g_doc_move_list_clear(g_doc_move_list *l)
{
    free(l->items);
    memset(l, 0, sizeof(*l));
}

/* ======================================================================== */
/* Per-game extraction                                                      */
/* ======================================================================== */

static void g_json_print_string(FILE *f, const char *s)
{
    ob_json_write(f, s, OB_JSON_PLAIN);
}

static void g_scan_root_cb_collect(const char *abs_dir, const char *rel_dir,
                                   const char *prefix, int data_idx, g_scan_ctx *ctx)
{
    g_scan_dir_rec(abs_dir, rel_dir, prefix, data_idx, ctx);
}

static int g_doc_is_move_source(const char *display, const char *text)
{
    char *copy, *p;
    int found = 0;
    if (!text) return 0;
    if (g_is_nonmove_doc(display)) return 0;
    if (g_ends_with_ci(display, ".html") || g_ends_with_ci(display, ".htm"))
        return 1;
    if (g_has_movelist_filename(display)) return 1;
    copy = g_strdup(text);
    if (!copy) return 0;
    p = copy;
    while (p && *p)
    {
        char *nl = strchr(p, '\n');
        char line[512];
        if (nl) *nl = 0;
        snprintf(line, sizeof(line), "%s", p);
        g_trim_inplace(line);
        if (g_line_is_move_section_heading(line))
        {
            found = 1;
            break;
        }
        p = nl ? nl + 1 : NULL;
    }
    free(copy);
    return found;
}

static int g_doc_is_generated_movesheet(const char *text)
{
    const char *p = text;
    int freecnt = 0, atk1 = 0, second = 0;
    if (!text) return 0;
    while ((p = g_ci_strstr(p, "freespecial")) != NULL) { freecnt++; p += 11; }
    p = text;
    while ((p = g_ci_strstr(p, "attack 1")) != NULL) { atk1++; p += 8; }
    if (g_ci_strstr(text, "on second hit")) second = 1;
    return (freecnt >= 2) || (atk1 >= 2 && second);
}

static int g_is_nonmove_doc(const char *display)
{
    char low[1200];
    snprintf(low, sizeof(low), "%s", display ? display : "");
    g_lower_slash(low);
    return strstr(low, "changelog") || strstr(low, "change log") ||
           strstr(low, "changes") || strstr(low, "cambios") ||
           strstr(low, "version history") || strstr(low, "version_history") ||
           strstr(low, "history") || strstr(low, "updates") ||
           strstr(low, "update") || strstr(low, "openborlog") ||
           strstr(low, "scriptlog") || strstr(low, "/logs/") ||
           strstr(low, "log.txt") || strstr(low, "credits") ||
           strstr(low, "credit") || strstr(low, "license") ||
           strstr(low, "licence") || strstr(low, "licencia") ||
           strstr(low, "aviso");
}

static int g_extract_game(const char *source_path, const char *out_dir,
                          const char *data_override, int force, const char *stats_csv,
                          int print_summary, const char *exe_dir, g_result *res_out)
{
    g_info gi;
    g_result res;
    char abs_src[1600], key[1200], game[512], libdir[1400];
    char info_path[2200], meta_dir[2000], meta_path[2200];
    char sha[65];
    g_meta meta;
    g_source src;
    g_data_root roots[4];
    char reviewed_file[2048];
    unsigned long long reviewed_hash, data_dirs, data_sig = 0;
    int root_count = 0;
    g_doc_list docs;
    g_img_list images;
    time_t data_mtime = 0;
    time_t src_mtime = 0;
    unsigned long long src_size = 0;
    long long src_ctime = 0;
    int source_is_dir;
    g_doc_move_list dms;
    int doc_counter = 0, doc_matches = 0, doc_unmatched = 0;
    time_t t0 = time(NULL);
    int i;

    memset(&gi, 0, sizeof(gi));
    memset(&res, 0, sizeof(res));
    memset(&meta, 0, sizeof(meta));
    memset(&docs, 0, sizeof(docs));
    memset(&images, 0, sizeof(images));
    memset(&dms, 0, sizeof(dms));
    memset(&src, 0, sizeof(src));
    gi.info.schema = 1;

    g_fullpath(source_path, abs_src, sizeof(abs_src));
    {
        size_t n = strlen(abs_src);
        while (n > 1 && (abs_src[n - 1] == '/' || abs_src[n - 1] == '\\'))
            abs_src[--n] = 0;
    }
    source_is_dir = g_is_dir(abs_src);
    {
        char utf8_src[2400];
#ifdef _WIN32
        g_long_utf8_path(abs_src, utf8_src, sizeof(utf8_src));
#else
        snprintf(utf8_src, sizeof(utf8_src), "%s", abs_src);
#endif
        g_stem(utf8_src, game, sizeof(game));
        gi_slugify(utf8_src, key, sizeof(key));
    }
    if (!source_is_dir && !g_is_file(abs_src))
    {
        snprintf(res.error, sizeof(res.error), "source not found");
        g_stats_append(stats_csv, game, "", 0, &res);
        if (res_out) *res_out = res;
        return 1;
    }
    snprintf(gi.info.game, sizeof(gi.info.game), "%s", game);
    g_iso_time(gi.info.generated, sizeof(gi.info.generated));
    g_mkdir_p(out_dir);
    snprintf(meta_dir, sizeof(meta_dir), "%s/.gameinfo_cache", out_dir);
    g_mkdir_p(meta_dir);
    snprintf(info_path, sizeof(info_path), "%s/%s.info.json", out_dir, key);
    snprintf(meta_path, sizeof(meta_path), "%s/%s.json", meta_dir, key);

    g_dirname(abs_src, libdir, sizeof(libdir));
    root_count = g_find_data_roots(abs_src, game, source_is_dir, data_override, roots, 4);
    for (i = 0; i < root_count; i++)
        g_data_tree_scan(roots[i].abs_path, roots[i].prefix, &data_mtime, &data_sig);
    data_dirs = g_data_dirs_hash(roots, root_count);
    if (!(data_override && data_override[0]))
    {
        g_loose_data_mtime(libdir, game, &data_mtime);
        g_loose_data_sig(libdir, game, &data_sig);
    }
    if (!data_sig) data_sig = 1;

    if (!source_is_dir)
    {
        g_stat_t st;
        if (g_stat(abs_src, &st) == 0)
        {
            src_size = (unsigned long long)st.st_size;
            src_mtime = st.st_mtime;
            src_ctime = (long long)st.st_ctime;
        }
    }
    else
    {
        g_mtime_tree_quick(abs_src, &src_mtime);
    }

    reviewed_file[0] = 0;
    if (exe_dir && exe_dir[0])
        g_join(reviewed_file, sizeof(reviewed_file), exe_dir, GI_REVIEWED_FILE);

    /* An info file with an empty "pak_sha256" was not made by this program
       (it always records one): it was written by hand and is kept. */
    if (g_info_is_hand_written(info_path))
    {
        fprintf(stderr, "extract-info: %s: hand-written info file kept\n", game);
        res.cached = 1;
        g_stats_append(stats_csv, game, key, 1, &res);
        if (print_summary)
        {
            printf("{\"game\":"); g_json_print_string(stdout, game);
            printf(",\"cache_key\":"); g_json_print_string(stdout, key);
            printf(",\"file\":"); g_json_print_string(stdout, info_path);
            printf(",\"cached\":true,\"hand_written\":true}\n");
        }
        if (res_out) *res_out = res;
        return 0;
    }

    g_meta_load(meta_path, &meta);
    if (!force && meta.valid && !source_is_dir &&
        meta.pak_size == src_size && meta.pak_mtime == (long long)src_mtime &&
        meta.has_ctime && meta.pak_ctime == src_ctime)
    {
        snprintf(sha, sizeof(sha), "%s", meta.sha);
    }
    else
    {
        if (!source_is_dir)
        {
            if (!g_file_sha256(abs_src, sha))
            {
                snprintf(res.error, sizeof(res.error), "could not hash pak");
                g_stats_append(stats_csv, game, key, 0, &res);
                if (res_out) *res_out = res;
                return 1;
            }
        }
        else
        {
            /* folder identity: hash data/models.txt content + name as a
             * stable proxy for read-only unpacked trees */
            char probe[2000];
            size_t ml = 0;
            g_join(probe, sizeof(probe), abs_src, "data/models.txt");
            if (!g_is_file(probe))
                g_join(probe, sizeof(probe), abs_src, "models.txt");
            {
                /* compute over models.txt bytes, or folder path when absent */
                char *txt = g_read_file(probe, &ml);
                sha256_ctx sc;
                sha_init(&sc);
                if (txt) { sha_update(&sc, txt, ml); free(txt); }
                else sha_update(&sc, abs_src, strlen(abs_src));
                sha_final(&sc, sha);
            }
        }
    }

    if (!force && meta.valid && meta.sha[0] && !strcmp(meta.sha, sha) &&
        meta.data_mtime == (long long)data_mtime &&
        (!meta.data_dirs || meta.data_dirs == data_dirs) &&
        (!meta.data_sig || meta.data_sig == data_sig) && g_is_file(info_path))
    {
        gi_info loaded;
        if (gi_load_files(info_path, NULL, &loaded) &&
            (meta.data_dirs || g_cached_paths_ok(&loaded, roots, root_count)))
        {
            /* a meta from before "data_sig" is kept as it is: only the
             * signature is recorded, the info file is not rebuilt */
            int meta_changed = !meta.data_dirs || !meta.data_sig;
            /* same hash, but the pak was renamed, copied or touched: keep the
             * info file and record the identity it now has */
            if (!source_is_dir && (!meta.has_ctime || meta.pak_ctime != src_ctime ||
                                   meta.pak_size != src_size ||
                                   meta.pak_mtime != (long long)src_mtime))
            {
                meta.pak_size = src_size;
                meta.pak_mtime = (long long)src_mtime;
                meta.pak_ctime = src_ctime;
                meta.has_ctime = 1;
                meta_changed = 1;
            }
            meta.data_dirs = data_dirs;
            meta.data_sig = data_sig;
            /* reviewed names added or changed since the file was built:
             * apply them to it without reading the game again */
            reviewed_hash = gi_reviewed_hash(sha, reviewed_file);
            if (reviewed_hash != meta.reviewed)
            {
                if (!gi_reviewed_apply(&loaded, sha, reviewed_file) ||
                    g_write_info_json(info_path, &loaded))
                {
                    meta.reviewed = reviewed_hash;
                    meta_changed = 1;
                }
                else
                    fprintf(stderr, "extract-info: %s: could not write reviewed names\n", game);
            }
            if (meta_changed)
                g_meta_write(meta_path, &meta);
            g_count_info(&loaded, &res);
            res.cached = 1;
            res.ocr_images = meta.ocr_images;
            res.ocr_frames = meta.ocr_frames;
            res.ocr_ok_frames = meta.ocr_ok_frames;
            res.seconds = difftime(time(NULL), t0);
            res.error[0] = 0;
            if (stats_csv && stats_csv[0])
                g_stats_append(stats_csv, game, key, 1, &res);
            if (print_summary)
            {
                printf("{\"game\":"); g_json_print_string(stdout, game);
                printf(",\"cache_key\":"); g_json_print_string(stdout, key);
                printf(",\"file\":"); g_json_print_string(stdout, info_path);
                printf(",\"cached\":true,\"characters\":%d,\"moves\":%d,"
                       "\"named_total\":%d,\"needs_check\":%d,\"images\":%d,"
                       "\"notes\":%d}\n", res.chars, res.moves, res.named_total,
                       res.needs_check, res.images, res.notes);
            }
            gi_info_free(&loaded);
            if (res_out) *res_out = res;
            return 0;
        }
        gi_info_free(&loaded);
    }

    if (!g_source_open(&src, abs_src))
    {
        snprintf(res.error, sizeof(res.error), "%s",
                 src.error[0] ? src.error : "could not open source");
        res.seconds = difftime(time(NULL), t0);
        g_stats_append(stats_csv, game, key, 0, &res);
        if (res_out) *res_out = res;
        return 1;
    }
    snprintf(gi.info.pak_sha256, sizeof(gi.info.pak_sha256), "%s", sha);

    /* playable characters + com moves */
    {
        char perr[256] = "";
        if (!g_extract_pak_characters(&src, &gi.info, perr, sizeof(perr)))
        {
            /* models.txt missing is tolerated (empty characters), matching
             * the schema; remember the reason only when the container failed */
            if (strstr(perr, "not found"))
                gi.info.char_count = gi.info.char_count;
        }
    }

    /* scan data roots for docs and images */
    (void)g_scan_root_cb_collect;
    {
        g_scan_ctx sctx;
        memset(&sctx, 0, sizeof(sctx));
        sctx.docs = &docs;
        sctx.images = &images;
        sctx.mtime = &data_mtime;
        sctx.exe_dir = exe_dir;
        for (i = 0; i < root_count; i++)
            g_scan_dir_rec(roots[i].abs_path, "", roots[i].prefix, i, &sctx);
        if (!(data_override && data_override[0]))
            g_scan_loose_data(libdir, game, exe_dir, &docs, &images, &data_mtime);
    }
    for (i = 0; i < docs.count; i++)
    {
        if (docs.items[i].error[0] && !docs.items[i].text)
            fprintf(stderr, "extract-info: %s: %s: skipped: %s\n", game,
                    docs.items[i].display, docs.items[i].error);
    }
    /* images inside the pak: only obviously move-list-ish names */
    if (src.is_pak)
    {
        for (i = 0; i < src.pak.count; i++)
        {
            const char *rel = src.pak.entries[i].name;
            if (g_pak_image_candidate(rel))
                g_img_list_add(&images, rel, "", rel, 1, -1);
        }
    }

    for (i = 0; i < docs.count; i++)
    {
        if (!docs.items[i].text) continue;
        if (!g_is_movelist_only_filename(docs.items[i].display) &&
            !g_is_nonmove_doc(docs.items[i].display))
            g_extract_controls_from_text(&gi, docs.items[i].text);
        if (g_doc_is_move_source(docs.items[i].display, docs.items[i].text) &&
            !g_doc_is_generated_movesheet(docs.items[i].text))
        {
            int is_movelist = g_has_movelist_filename(docs.items[i].display) ||
                              g_doc_mentions_movelist(docs.items[i].text);
            g_parse_move_document(&gi.info, docs.items[i].text, docs.items[i].display,
                                  0, is_movelist, 0, &dms);
        }
    }
    if (gi.info.control_count == 0)
        g_add_default_controls(&gi);
    g_add_doc_notes(&gi, docs.items, docs.count);
    g_extract_description(&gi, docs.items, docs.count);

    /* images: OCR + classification + documented moves */
    {
        int ocr_avail = gi_ocr_available();
        char langcsv[128] = "eng";
        size_t lu = 3;
        int di;
        for (di = 0; di < docs.count; di++)
        {
            const char *code = NULL;
            if (!strcmp(docs.items[di].lang, "it")) code = "ita";
            else if (!strcmp(docs.items[di].lang, "es")) code = "spa";
            else if (!strcmp(docs.items[di].lang, "pt")) code = "por";
            else if (!strcmp(docs.items[di].lang, "fr")) code = "fra";
            else if (!strcmp(docs.items[di].lang, "de")) code = "deu";
            else if (!strcmp(docs.items[di].lang, "el")) code = "ell";
            else if (!strcmp(docs.items[di].lang, "ja")) code = "jpn";
            if (code && !strstr(langcsv, code) && lu + 4 < sizeof(langcsv))
                lu += (size_t)snprintf(langcsv + lu, sizeof(langcsv) - lu, ",%s", code);
        }
        gi_ocr_set_langs_csv(langcsv);
        for (i = 0; i < images.count; i++)
        {
            g_img_src *im = &images.items[i];
            unsigned char *bytes = NULL;
            size_t blen = 0;
            char hint[24], kind[24];
            char *ocr = NULL;
            int frames = 0, ok_frames = 0;
            int parsed_moves = 0;
            g_classify_hint(im->display, hint, sizeof(hint));
            snprintf(kind, sizeof(kind), "%s", hint);
            if (g_image_asset_skip(im->display, hint))
            {
                const char *dbg = getenv("ROMSETBOR_GAMEINFO_OCR_DUMP");
                (void)dbg;
                g_info_add_image(&gi, im->display, kind);
                continue;
            }
            if (im->is_pak)
                g_pak_read(&src.pak, g_pak_find(&src.pak, im->rel), &bytes, &blen);
            else
            {
                size_t l = 0;
                char *buf = g_read_file(im->abs_path, &l);
                if (buf) { bytes = (unsigned char *)buf; blen = l; }
            }
            if (bytes && blen > 0 && blen <= 64 * 1024 * 1024 && ocr_avail)
            {
                int f2 = 0, o2 = 0;
                res.ocr_images++;
                if (gi_ocr_image_bytes(bytes, blen, &ocr, &f2, &o2))
                {
                    res.ocr_frames += f2;
                    res.ocr_ok_frames += o2;
                    frames = f2;
                    ok_frames = o2;
                }
                else
                {
                    res.ocr_frames += f2;
                    res.ocr_ok_frames += o2;
                }
            }
            free(bytes);
            {
                const char *dbg = getenv("ROMSETBOR_GAMEINFO_OCR_DUMP");
                if (dbg && dbg[0] && ocr && ocr[0])
                {
                    FILE *df = fopen(dbg, "ab");
                    if (df)
                    {
                        fprintf(df, "\n===== %s =====\n%s\n", im->display, ocr);
                        fclose(df);
                    }
                }
            }
            if (ocr && ocr[0])
            {
                g_doc_move_list ocr_dm;
                int hint_move = !strcmp(hint, "movelist") ||
                                g_is_ocr_movelist_hint(im->display);
                int hint_cover = !strcmp(hint, "cover");
                int clue = g_doc_mentions_movelist(ocr) != 0 ||
                           g_ci_strstr(ocr, "attack") != NULL ||
                           g_ci_strstr(ocr, "button") != NULL ||
                           g_ci_strstr(ocr, "special") != NULL ||
                           g_ci_strstr(ocr, "jump") != NULL ||
                           g_ci_strstr(ocr, "press") != NULL;
                memset(&ocr_dm, 0, sizeof(ocr_dm));
                if (!hint_cover || g_doc_mentions_movelist(ocr))
                {
                    g_parse_move_document(&gi.info, ocr, im->display, 1,
                                          hint_move,
                                          (frames > 1 && ok_frames * 2 < frames) ||
                                          strlen(ocr) < 60, &ocr_dm);
                }
                parsed_moves = ocr_dm.count;
                {
                    int keep = 0;
                    if (hint_move) keep = parsed_moves > 0;
                    else if (!hint_cover && clue && parsed_moves >= 3) keep = 1;
                    if (keep && parsed_moves >= 2 &&
                        strcmp(kind, "cover") != 0)
                        snprintf(kind, sizeof(kind), "movelist");
                    if (keep)
                    {
                        int k;
                        for (k = 0; k < ocr_dm.count; k++)
                        {
                            g_doc_move *dm = &ocr_dm.items[k];
                            g_doc_move_add(&dms, dm->name, dm->input, dm->input_display,
                                           dm->char_hint, dm->has_input, 1, dm->file,
                                           dm->base_conf, dm->ocr_low);
                        }
                    }
                }
                free(ocr_dm.items);
            }
            free(ocr);
            g_info_add_image(&gi, im->display, kind);
        }
    }

    g_apply_doc_moves(&gi.info, &dms, &doc_counter, &doc_matches, &doc_unmatched);
    (void)doc_matches;
    gi_reviewed_apply(&gi.info, sha, reviewed_file);
    {
        int keep_oi = res.ocr_images, keep_of = res.ocr_frames, keep_ok = res.ocr_ok_frames;
        g_count_info(&gi.info, &res);
        res.ocr_images = keep_oi;
        res.ocr_frames = keep_of;
        res.ocr_ok_frames = keep_ok;
    }
    res.cached = 0;
    res.error[0] = 0;
    if (!g_write_info_json(info_path, &gi.info))
    {
        snprintf(res.error, sizeof(res.error), "could not write info.json");
        res.seconds = difftime(time(NULL), t0);
        g_stats_append(stats_csv, game, key, 0, &res);
        g_info_free(&gi);
        g_doc_list_clear(&docs);
        g_img_list_clear(&images);
        g_doc_move_list_clear(&dms);
        g_source_close(&src);
        if (res_out) *res_out = res;
        return 1;
    }
    meta.valid = 1;
    snprintf(meta.sha, sizeof(meta.sha), "%s", sha);
    meta.pak_size = src_size;
    meta.pak_mtime = (long long)src_mtime;
    meta.pak_ctime = src_ctime;
    meta.has_ctime = !source_is_dir;
    meta.data_mtime = (long long)data_mtime;
    meta.data_dirs = data_dirs;
    meta.data_sig = data_sig;
    meta.ocr_images = res.ocr_images;
    meta.ocr_frames = res.ocr_frames;
    meta.ocr_ok_frames = res.ocr_ok_frames;
    meta.reviewed = gi_reviewed_hash(sha, reviewed_file);
    g_meta_write(meta_path, &meta);
    res.seconds = difftime(time(NULL), t0);
    g_stats_append(stats_csv, game, key, 1, &res);
    if (print_summary)
    {
        printf("{\"game\":"); g_json_print_string(stdout, game);
        printf(",\"cache_key\":"); g_json_print_string(stdout, key);
        printf(",\"file\":"); g_json_print_string(stdout, info_path);
        printf(",\"cached\":false,\"characters\":%d,\"moves\":%d,"
               "\"named_total\":%d,\"needs_check\":%d,\"images\":%d,"
               "\"notes\":%d}\n", res.chars, res.moves, res.named_total,
               res.needs_check, res.images, res.notes);
    }
    g_info_free(&gi);
    g_doc_list_clear(&docs);
    g_img_list_clear(&images);
    g_doc_move_list_clear(&dms);
    g_source_close(&src);
    if (res_out) *res_out = res;
    return 0;
}

/* collection cleanup helpers (kept after use via prototypes) */

int gameinfo_extract_one(const char *source, const char *out_dir,
                         const char *data_dir_override, int force,
                         const char *stats_csv, const char *exe_dir)
{
    g_result res;
    memset(&res, 0, sizeof(res));
    if (!source || !source[0] || !out_dir || !out_dir[0])
    {
        fprintf(stderr, "extract-info: source and --out are required\n");
        return 1;
    }
    {
        int rc = g_extract_game(source, out_dir, data_dir_override, force, stats_csv, 1, exe_dir, &res);
        if (rc != 0 && res.error[0])
            fprintf(stderr, "extract-info: %s\n", res.error);
        return rc;
    }
}

int gameinfo_extract_all(const char *library_root, const char *out_dir,
                         int force, const char *stats_csv, const char *exe_dir)
{
    char **names = NULL;
    char **paths = NULL;
    int count = 0, cap = 0, i;
    char root[1400];

    if (!library_root || !out_dir || !out_dir[0])
    {
        fprintf(stderr, "extract-info-all: --library and --out are required\n");
        return 1;
    }
    g_fullpath(library_root, root, sizeof(root));
#ifdef _WIN32
    {
        wchar_t wroot[2048], wpat[2100];
        WIN32_FIND_DATAW fd;
        HANDLE h;
        if (MultiByteToWideChar(CP_ACP, 0, root, -1, wroot, 2048) <= 0)
        {
            fprintf(stderr, "extract-info-all: cannot decode library path\n");
            return 1;
        }
        swprintf(wpat, sizeof(wpat) / sizeof(wpat[0]), L"%ls\\*.pak", wroot);
        h = FindFirstFileW(wpat, &fd);
        if (h == INVALID_HANDLE_VALUE)
        {
            fprintf(stderr, "extract-info-all: no .pak files in '%s'\n", library_root);
            return 1;
        }
        do
        {
            char uname[1024], shortp[2200], fulla[2200];
            wchar_t wfull[2100];
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            g_utf8_from_wide(fd.cFileName, uname, sizeof(uname));
            if (!g_ends_with_ci(uname, ".pak"))
                continue;
            swprintf(wfull, sizeof(wfull) / sizeof(wfull[0]), L"%ls\\%ls", wroot, fd.cFileName);
            if (!g_short_path_wide(wfull, shortp, sizeof(shortp)))
            {
                if (!g_wide_to_ansi(wfull, fulla, sizeof(fulla)))
                    snprintf(fulla, sizeof(fulla), "%s", root);
                snprintf(shortp, sizeof(shortp), "%s", fulla);
            }
            if (count >= cap)
            {
                int nc = cap ? cap * 2 : 128;
                names = (char **)g_xrealloc(names, (size_t)nc * sizeof(char *));
                paths = (char **)g_xrealloc(paths, (size_t)nc * sizeof(char *));
                cap = nc;
            }
            names[count] = g_strdup(uname);
            paths[count] = g_strdup(shortp);
            count++;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
#else
    {
        DIR *dp = opendir(root);
        struct dirent *de;
        if (!dp)
        {
            fprintf(stderr, "extract-info-all: cannot open library '%s'\n", library_root);
            return 1;
        }
        while ((de = readdir(dp)) != NULL)
        {
            char path[2000];
            g_stat_t st;
            if (!g_ends_with_ci(de->d_name, ".pak"))
                continue;
            g_join(path, sizeof(path), root, de->d_name);
            if (g_stat(path, &st) != 0 || (st.st_mode & S_IFMT) == S_IFDIR)
                continue;
            if (count >= cap)
            {
                int nc = cap ? cap * 2 : 128;
                names = (char **)g_xrealloc(names, (size_t)nc * sizeof(char *));
                paths = (char **)g_xrealloc(paths, (size_t)nc * sizeof(char *));
                cap = nc;
            }
            names[count] = g_strdup(de->d_name);
            paths[count] = g_strdup(path);
            count++;
        }
        closedir(dp);
    }
#endif
    if (count <= 0)
    {
        fprintf(stderr, "extract-info-all: no .pak files in '%s'\n", library_root);
        free(names);
        free(paths);
        return 1;
    }
    {
        /* sort pairs by display name (case-insensitive) */
        int a, b;
        for (a = 0; a < count; a++)
            for (b = a + 1; b < count; b++)
                if (strcasecmp(names[a], names[b]) > 0)
                {
                    char *tn = names[a]; names[a] = names[b]; names[b] = tn;
                    {
                        char *tp = paths[a]; paths[a] = paths[b]; paths[b] = tp;
                    }
                }
    }
    if (!g_mkdir_p(out_dir))
    {
        fprintf(stderr, "extract-info-all: cannot create output directory '%s'\n", out_dir);
        for (i = 0; i < count; i++) { free(names[i]); free(paths[i]); }
        free(names);
        free(paths);
        return 1;
    }
    for (i = 0; i < count; i++)
    {
        char game[512];
        g_result res;
        memset(&res, 0, sizeof(res));
        g_stem(names[i], game, sizeof(game));
        g_extract_game(paths[i], out_dir, NULL, force, stats_csv, 0, exe_dir, &res);
        printf("{\"done\":%d,\"total\":%d,\"game\":", i + 1, count);
        g_json_print_string(stdout, game);
        printf("}\n");
        fflush(stdout);
        if (res.error[0])
            fprintf(stderr, "extract-info: %s: %s\n", game, res.error);
    }
    for (i = 0; i < count; i++) { free(names[i]); free(paths[i]); }
    free(names);
    free(paths);
    return 0;
}
