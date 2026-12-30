/*
 * RomsetBOR self-update implementation.
 *
 * Network: WinHTTP (no external curl/process dependency). Checksum: built-in
 * SHA-256. Zip: central-directory reader + zlib raw inflate. The actual swap
 * happens after the engine exits in the tiny hidden romsetbor-updater.exe
 * helper, which waits for this process id, backs up the current engine files
 * under backups\updates\<timestamp>\, swaps the staged files and optionally
 * relaunches.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <time.h>

#include "self_update.h"
#include "update_pubkey.h"

#ifndef ROMSETBOR_VERSION
#define ROMSETBOR_VERSION "1.0 beta 9"
#endif

#define SU_API_DEFAULT "https://api.github.com"
#define SU_API_REPO "emperorgr/RomsetBOR"

typedef struct
{
    char *data;
    size_t len;
    size_t cap;
} SuBuf;

static int buf_reserve(SuBuf *b, size_t extra)
{
    size_t need;
    char *p;
    if (!b)
        return 0;
    if (extra > (size_t)-1 - b->len - 1)
        return 0;
    need = b->len + extra + 1;
    if (need <= b->cap)
        return 1;
    if (b->cap == 0)
        b->cap = 256;
    while (b->cap < need)
    {
        if (b->cap > ((size_t)-1) / 2)
        {
            b->cap = need;
            break;
        }
        b->cap *= 2;
    }
    p = (char *)realloc(b->data, b->cap);
    if (!p)
        return 0;
    b->data = p;
    return 1;
}

static int buf_append(SuBuf *b, const void *data, size_t n)
{
    if (!buf_reserve(b, n))
        return 0;
    if (n)
        memcpy(b->data + b->len, data, n);
    b->len += n;
    b->data[b->len] = 0;
    return 1;
}

static int buf_append_str(SuBuf *b, const char *s)
{
    return buf_append(b, s, strlen(s));
}

static int buf_append_char(SuBuf *b, char c)
{
    return buf_append(b, &c, 1);
}

static void buf_free(SuBuf *b)
{
    if (b)
    {
        free(b->data);
        b->data = NULL;
        b->len = b->cap = 0;
    }
}

#ifdef _WIN32

#include <windows.h>
#include <winhttp.h>
#include <zlib.h>
#include <bcrypt.h>

#ifndef SU_MAX_PATH
#define SU_MAX_PATH 2048
#endif

static int su_studio_forced;

const char *su_installed_version(void)
{
    return ROMSETBOR_VERSION;
}

void su_set_studio_launch(int forced)
{
    su_studio_forced = forced ? 1 : 0;
}

int su_is_studio_launch(void)
{
    const char *v;
    char buf[32];
    size_t i, n;

    if (su_studio_forced)
        return 1;
    v = getenv("ROMSET_STUDIO_LAUNCH");
    if (!v || !*v)
        return 0;
    snprintf(buf, sizeof(buf), "%s", v);
    for (i = 0; buf[i]; i++)
        buf[i] = (char)tolower((unsigned char)buf[i]);
    n = strlen(buf);
    while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t' ||
                     buf[n - 1] == '\r' || buf[n - 1] == '\n'))
        buf[--n] = 0;
    if (!buf[0] || !strcmp(buf, "0") || !strcmp(buf, "off") ||
        !strcmp(buf, "false") || !strcmp(buf, "no"))
        return 0;
    return 1;
}

void su_api_base(char *out, size_t size)
{
    const char *v;
    size_t n;

    if (!out || !size)
        return;
    v = getenv("ROMSETBOR_UPDATE_API_BASE");
    if (!v || !*v)
        v = getenv("RS_UPDATE_API_BASE");
    if (!v || !*v)
        v = SU_API_DEFAULT;
    while (*v == ' ' || *v == '\t')
        v++;
    snprintf(out, size, "%s", v);
    n = strlen(out);
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t' ||
                     out[n - 1] == '\r' || out[n - 1] == '\n' ||
                     out[n - 1] == '/'))
        out[--n] = 0;
}

/* ---------------------------------------------------------------- small utils */

static void su_err(char *err, size_t size, const char *fmt, ...)
{
    va_list ap;
    if (!err || !size)
        return;
    va_start(ap, fmt);
    vsnprintf(err, size, fmt, ap);
    va_end(ap);
}

static int su_ci_equal(const char *a, const char *b)
{
    if (!a || !b)
        return 0;
    return _stricmp(a, b) == 0;
}

static int su_ci_equal_n(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
    {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb)
            return 0;
        if (!ca)
            return 1;
    }
    return 1;
}

static int su_ci_ends(const char *s, const char *suffix)
{
    size_t ls, lf;
    if (!s || !suffix)
        return 0;
    ls = strlen(s);
    lf = strlen(suffix);
    if (lf > ls)
        return 0;
    return _stricmp(s + ls - lf, suffix) == 0;
}

static int su_ci_starts(const char *s, const char *prefix)
{
    size_t n = strlen(prefix);
    if (strlen(s) < n)
        return 0;
    return su_ci_equal_n(s, prefix, n);
}

static void su_copy(char *dst, size_t size, const char *src)
{
    if (!dst || !size)
        return;
    if (!src)
        src = "";
    snprintf(dst, size, "%s", src);
}

static int su_is_hex64(const char *s)
{
    int i;
    if (!s)
        return 0;
    if (strlen(s) != 64)
        return 0;
    for (i = 0; i < 64; i++)
        if (!isxdigit((unsigned char)s[i]))
            return 0;
    return 1;
}

static int mkdir_one(const char *path)
{
    if (CreateDirectoryA(path, NULL))
        return 1;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

/* Create all directories of path (both separators accepted). */
static int mkdir_p(const char *path)
{
    char tmp[SU_MAX_PATH];
    size_t len, i;

    if (!path || !*path)
        return 0;
    len = strlen(path);
    if (len >= sizeof(tmp))
        return 0;
    memcpy(tmp, path, len + 1);
    for (i = 1; i < len; i++)
    {
        if ((tmp[i] == '\\' || tmp[i] == '/') &&
            !(i == 2 && tmp[1] == ':'))
        {
            char save = tmp[i];
            tmp[i] = 0;
            if (!mkdir_one(tmp))
                return 0;
            tmp[i] = save;
        }
    }
    if (len > 1 && (tmp[len - 1] == '\\' || tmp[len - 1] == '/'))
    {
        tmp[len - 1] = 0;
        if (!tmp[0])
            return 1;
    }
    return mkdir_one(tmp);
}

static int path_exists(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES;
}

static int path_is_dir(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void remove_tree(const char *path)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char pattern[SU_MAX_PATH];
    char child[SU_MAX_PATH];

    if (!path || !path[0])
        return;
    if (!path_is_dir(path))
    {
        DeleteFileA(path);
        return;
    }
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
    h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
                continue;
            snprintf(child, sizeof(child), "%s\\%s", path, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                remove_tree(child);
            else
            {
                SetFileAttributesA(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(child);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(path);
}

static void make_stamp(char *out, size_t size)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(out, size, "%04u%02u%02u-%02u%02u%02u-%03u",
             (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
             (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
             (unsigned)st.wMilliseconds);
}

/* ---------------------------------------------------------------- SHA-256 */

typedef struct
{
    uint32_t state[8];
    uint64_t bitlen;
    unsigned char data[64];
    size_t datalen;
} SuSha256;

static const uint32_t sha_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t rotr32(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(SuSha256 *ctx, const unsigned char block[64])
{
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    for (i = 16; i < 64; i++)
    {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];
    for (i = 0; i < 64; i++)
    {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + sha_k[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(SuSha256 *ctx)
{
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(SuSha256 *ctx, const unsigned char *data, size_t len)
{
    size_t i;
    for (i = 0; i < len; i++)
    {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64)
        {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(SuSha256 *ctx, unsigned char hash[32])
{
    size_t i = ctx->datalen;
    if (i < 56)
    {
        ctx->data[i++] = 0x80;
        while (i < 56)
            ctx->data[i++] = 0;
    }
    else
    {
        ctx->data[i++] = 0x80;
        while (i < 64)
            ctx->data[i++] = 0;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8;
    for (i = 0; i < 8; i++)
        ctx->data[63 - i] = (unsigned char)(ctx->bitlen >> (i * 8));
    sha256_transform(ctx, ctx->data);
    for (i = 0; i < 4; i++)
    {
        int j;
        for (j = 0; j < 8; j++)
            hash[i + j * 4] = (unsigned char)((ctx->state[j] >> (24 - i * 8)) & 0xff);
    }
}

static int sha256_file(const char *path, char out[65])
{
    FILE *f = fopen(path, "rb");
    unsigned char buf[65536];
    size_t n;
    SuSha256 ctx;
    unsigned char hash[32];
    static const char hex[] = "0123456789abcdef";
    int i;

    if (!f)
        return 0;
    sha256_init(&ctx);
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        sha256_update(&ctx, buf, n);
    fclose(f);
    sha256_final(&ctx, hash);
    for (i = 0; i < 32; i++)
    {
        out[i * 2] = hex[hash[i] >> 4];
        out[i * 2 + 1] = hex[hash[i] & 15];
    }
    out[64] = 0;
    return 1;
}

/* ---------------------------------------------------------------- JSON */

static const char *json_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    return p;
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int append_utf8(SuBuf *b, unsigned cp)
{
    char t[4];
    size_t n;
    if (cp < 0x80)
    {
        t[0] = (char)cp; n = 1;
    }
    else if (cp < 0x800)
    {
        t[0] = (char)(0xC0 | (cp >> 6));
        t[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    }
    else if (cp < 0x10000)
    {
        t[0] = (char)(0xE0 | (cp >> 12));
        t[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        t[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    }
    else
    {
        t[0] = (char)(0xF0 | (cp >> 18));
        t[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        t[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        t[3] = (char)(0x80 | (cp & 0x3F));
        n = 4;
    }
    return buf_append(b, t, n);
}

/* Parse a JSON string at p (must point at '"'). If out is non-NULL, store in out. */
static const char *json_string(const char *p, char *out, size_t outsize)
{
    SuBuf b;
    size_t stored = 0;

    if (*p != '"')
        return NULL;
    p++;
    if (out && outsize)
        out[0] = 0;
    memset(&b, 0, sizeof(b));
    while (*p && *p != '"')
    {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\')
        {
            char esc = *p++;
            char tmp[8];
            const char *ins = NULL;
            size_t ilen = 0;

            if (!esc)
            {
                buf_free(&b);
                return NULL;
            }
            switch (esc)
            {
            case '"': tmp[0] = '"'; ins = tmp; ilen = 1; break;
            case '\\': tmp[0] = '\\'; ins = tmp; ilen = 1; break;
            case '/': tmp[0] = '/'; ins = tmp; ilen = 1; break;
            case 'b': tmp[0] = '\b'; ins = tmp; ilen = 1; break;
            case 'f': tmp[0] = '\f'; ins = tmp; ilen = 1; break;
            case 'n': tmp[0] = '\n'; ins = tmp; ilen = 1; break;
            case 'r': tmp[0] = '\r'; ins = tmp; ilen = 1; break;
            case 't': tmp[0] = '\t'; ins = tmp; ilen = 1; break;
            case 'u':
            {
                int k;
                unsigned cp = 0;
                for (k = 0; k < 4; k++)
                {
                    int hv = hexval((unsigned char)*p);
                    if (hv < 0)
                    {
                        buf_free(&b);
                        return NULL;
                    }
                    cp = (cp << 4) | (unsigned)hv;
                    p++;
                }
                if (cp >= 0xD800 && cp <= 0xDBFF && p[0] == '\\' && p[1] == 'u')
                {
                    unsigned lo = 0;
                    int ok = 1;
                    p += 2;
                    for (k = 0; k < 4; k++)
                    {
                        int hv = hexval((unsigned char)*p);
                        if (hv < 0) { ok = 0; break; }
                        lo = (lo << 4) | (unsigned)hv;
                        p++;
                    }
                    if (ok && lo >= 0xDC00 && lo <= 0xDFFF)
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                {
                    SuBuf ub;
                    memset(&ub, 0, sizeof(ub));
                    if (!append_utf8(&ub, cp))
                    {
                        buf_free(&ub);
                        buf_free(&b);
                        return NULL;
                    }
                    if (ub.data)
                    {
                        if (out && outsize)
                        {
                            if (stored + ub.len < outsize)
                            {
                                memcpy(out + stored, ub.data, ub.len);
                                stored += ub.len;
                                out[stored] = 0;
                            }
                        }
                    }
                    buf_free(&ub);
                }
                continue;
            }
            default:
                buf_free(&b);
                return NULL;
            }
            if (ins && out && outsize)
            {
                if (stored + ilen < outsize)
                {
                    memcpy(out + stored, ins, ilen);
                    stored += ilen;
                    out[stored] = 0;
                }
            }
        }
        else
        {
            if (out && outsize && stored + 1 < outsize)
            {
                out[stored++] = (char)c;
                out[stored] = 0;
            }
        }
    }
    buf_free(&b);
    if (*p != '"')
        return NULL;
    return p + 1;
}

static const char *json_skip_value(const char *p)
{
    p = json_ws(p);
    if (*p == '"')
        return json_string(p, NULL, 0);
    if (*p == '{' || *p == '[')
    {
        int depth = 0;
        while (*p)
        {
            if (*p == '"')
            {
                const char *n = json_string(p, NULL, 0);
                if (!n)
                    return NULL;
                p = n;
                continue;
            }
            if (*p == '{' || *p == '[')
                depth++;
            else if (*p == '}' || *p == ']')
            {
                depth--;
                if (depth == 0)
                    return p + 1;
            }
            p++;
        }
        return NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' &&
           *p != '\t' && *p != '\r' && *p != '\n')
        p++;
    return p;
}

/* Return pointer to the value of a field in the object starting at obj. */
static const char *json_field(const char *obj, const char *key)
{
    const char *p = json_ws(obj);
    if (*p != '{')
        return NULL;
    p = json_ws(p + 1);
    while (*p && *p != '}')
    {
        char name[128];
        const char *after;
        if (*p != '"')
            return NULL;
        after = json_string(p, name, sizeof(name));
        if (!after)
            return NULL;
        p = json_ws(after);
        if (*p != ':')
            return NULL;
        p = json_ws(p + 1);
        if (!strcmp(name, key))
            return p;
        p = json_skip_value(p);
        if (!p)
            return NULL;
        p = json_ws(p);
        if (*p == ',')
        {
            p = json_ws(p + 1);
            continue;
        }
        break;
    }
    return NULL;
}

static int json_get_string(const char *obj, const char *key, char *out, size_t size)
{
    const char *v = json_field(obj, key);
    if (!v || *v != '"')
        return 0;
    return json_string(v, out, size) != NULL;
}

static int json_get_u64(const char *obj, const char *key, unsigned long long *out)
{
    const char *v = json_field(obj, key);
    char *end = NULL;
    unsigned long long n;
    if (!v)
        return 0;
    n = strtoull(v, &end, 10);
    if (end == v)
        return 0;
    *out = n;
    return 1;
}

static int parse_release_json(const char *json, SuRelease *rel, char *err, size_t errsize)
{
    const char *p;
    char msg[512];

    memset(rel, 0, sizeof(*rel));
    p = json_ws(json);
    if (*p != '{')
    {
        su_err(err, errsize, "GitHub answer is not a release object");
        return 0;
    }
    if (json_get_string(p, "message", msg, sizeof(msg)) && msg[0])
    {
        su_err(err, errsize, "GitHub API: %s", msg);
        return 0;
    }
    json_get_string(p, "tag_name", rel->tag, sizeof(rel->tag));
    json_get_string(p, "name", rel->name, sizeof(rel->name));
    json_get_string(p, "body", rel->notes, sizeof(rel->notes));
    if (!json_get_string(p, "published_at", rel->published, sizeof(rel->published)))
        json_get_string(p, "created_at", rel->published, sizeof(rel->published));
    json_get_string(p, "html_url", rel->html_url, sizeof(rel->html_url));

    {
        const char *a = json_field(p, "assets");
        if (a)
        {
            a = json_ws(a);
            if (*a == '[')
            {
                a = json_ws(a + 1);
                while (*a && *a != ']')
                {
                    if (*a == '{')
                    {
                        char name[256], url[2048];
                        unsigned long long size = 0;
                        name[0] = url[0] = 0;
                        json_get_string(a, "name", name, sizeof(name));
                        json_get_string(a, "browser_download_url", url, sizeof(url));
                        json_get_u64(a, "size", &size);
                        if (name[0] && rel->asset_count < SU_MAX_ASSETS)
                        {
                            SuAsset *as = &rel->assets[rel->asset_count++];
                            su_copy(as->name, sizeof(as->name), name);
                            su_copy(as->url, sizeof(as->url), url);
                            as->size = size;
                        }
                    }
                    a = json_skip_value(a);
                    if (!a)
                        break;
                    a = json_ws(a);
                    if (*a == ',')
                        a = json_ws(a + 1);
                }
            }
        }
    }
    if (!rel->tag[0])
    {
        su_err(err, errsize, "GitHub release answer has no tag_name");
        return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- versions */

typedef struct
{
    unsigned long major, minor, patch;
    char pre[8][32];
    int pre_count;
} SuVer;

static int pre_cmp(const char *a, const char *b)
{
    int an = 1, bn = 1, i;
    for (i = 0; a[i]; i++)
        if (!isdigit((unsigned char)a[i]))
            an = 0;
    for (i = 0; b[i]; i++)
        if (!isdigit((unsigned char)b[i]))
            bn = 0;
    if (an && bn)
    {
        unsigned long va = strtoul(a, NULL, 10);
        unsigned long vb = strtoul(b, NULL, 10);
        if (va < vb) return -1;
        if (va > vb) return 1;
        return 0;
    }
    if (an && !bn)
        return -1;
    if (!an && bn)
        return 1;
    return _stricmp(a, b);
}

static void strip_tag_decoration(char *s)
{
    for (;;)
    {
        static const char *prefixes[] = {
            "romsetstudio", "romset studio", "romsetbor", "romset bor",
            "testdb", "engines", "app"
        };
        size_t i;
        int stripped = 0;
        for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++)
        {
            size_t n = strlen(prefixes[i]);
            if (su_ci_equal_n(s, prefixes[i], n))
            {
                char c = s[n];
                if (!c || c == ' ' || c == '-' || c == '_' || c == ':')
                {
                    memmove(s, s + n, strlen(s + n) + 1);
                    while (*s == ' ' || *s == '-' || *s == '_' || *s == ':')
                        memmove(s, s + 1, strlen(s + 1) + 1);
                    stripped = 1;
                    break;
                }
            }
        }
        if (!stripped && (s[0] == 'v' || s[0] == 'V') && isdigit((unsigned char)s[1]))
        {
            memmove(s, s + 1, strlen(s + 1) + 1);
            stripped = 1;
        }
        if (!stripped)
            break;
    }
}

static int parse_version(const char *text, SuVer *v)
{
    char buf[256];
    char *p;
    const char *q;
    int count = 0;
    unsigned long nums[3] = { 0, 0, 0 };

    memset(v, 0, sizeof(*v));
    if (!text)
        return 0;
    while (*text == ' ' || *text == '\t')
        text++;
    su_copy(buf, sizeof(buf), text);
    {
        size_t n = strlen(buf);
        while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t' || buf[n - 1] == '\r' || buf[n - 1] == '\n'))
            buf[--n] = 0;
    }
    strip_tag_decoration(buf);
    if (!isdigit((unsigned char)buf[0]))
        return 0;
    p = buf;
    while (count < 3)
    {
        char *start = p;
        char *end = NULL;
        if (!isdigit((unsigned char)*p))
            break;
        nums[count] = strtoul(p, &end, 10);
        if (end == start)
            break;
        p = end;
        count++;
        if (count < 3 && *p == '.')
            p++;
        else
            break;
    }
    if (!count)
        return 0;
    v->major = nums[0];
    v->minor = nums[1];
    v->patch = nums[2];
    while (*p == '.' || *p == '-' || *p == '_' || *p == ' ')
        p++;
    q = p;
    while (*q && v->pre_count < 8)
    {
        char tok[32];
        size_t len = 0;
        while (*q && *q != '.' && *q != '-' && *q != '_' && *q != ' ')
        {
            if (len + 1 < sizeof(tok))
                tok[len++] = (char)tolower((unsigned char)*q);
            q++;
        }
        tok[len] = 0;
        if (len)
        {
            size_t piece_start = 0, piece_i;
            for (piece_i = 1; piece_i <= len; piece_i++)
            {
                int boundary = (piece_i == len) ||
                    (isdigit((unsigned char)tok[piece_i]) != isdigit((unsigned char)tok[piece_i - 1]));
                if (boundary)
                {
                    char piece[32];
                    size_t piece_len = piece_i - piece_start;
                    if (piece_len >= sizeof(piece))
                        piece_len = sizeof(piece) - 1;
                    memcpy(piece, tok + piece_start, piece_len);
                    piece[piece_len] = 0;
                    if (piece_len && v->pre_count < 8)
                        su_copy(v->pre[v->pre_count++], sizeof(v->pre[0]), piece);
                    piece_start = piece_i;
                }
            }
        }
        while (*q == '.' || *q == '-' || *q == '_' || *q == ' ')
            q++;
    }
    return 1;
}

static int version_cmp(const SuVer *a, const SuVer *b)
{
    int i;
    if (a->major != b->major) return a->major < b->major ? -1 : 1;
    if (a->minor != b->minor) return a->minor < b->minor ? -1 : 1;
    if (a->patch != b->patch) return a->patch < b->patch ? -1 : 1;
    if (a->pre_count == 0 && b->pre_count == 0) return 0;
    if (a->pre_count == 0) return 1;
    if (b->pre_count == 0) return -1;
    for (i = 0; i < a->pre_count && i < b->pre_count; i++)
    {
        int c = pre_cmp(a->pre[i], b->pre[i]);
        if (c)
            return c;
    }
    if (a->pre_count == b->pre_count) return 0;
    return a->pre_count < b->pre_count ? -1 : 1;
}

static int semver_is_newer(const char *installed, const char *latest)
{
    SuVer vi, vl;
    if (!parse_version(latest, &vl))
        return 0;
    if (!installed || !*installed)
        return 1;
    if (!parse_version(installed, &vi))
        return 1;
    return version_cmp(&vl, &vi) > 0;
}

static void display_tag_version(const char *tag, char *out, size_t size)
{
    char buf[256];
    su_copy(buf, sizeof(buf), tag ? tag : "");
    strip_tag_decoration(buf);
    su_copy(out, size, buf);
}

/* ---------------------------------------------------------------- HTTP */

typedef struct
{
    int https;
    char host[256];
    unsigned short port;
    char path[4096];
} SuUrl;

static int parse_url(const char *url, SuUrl *u, char *err, size_t errsize)
{
    const char *p, *auth, *slash;
    size_t auth_len, host_len;

    memset(u, 0, sizeof(*u));
    p = url;
    if (su_ci_starts(p, "https://"))
    {
        u->https = 1;
        auth = p + 8;
        u->port = 443;
    }
    else if (su_ci_starts(p, "http://"))
    {
        u->https = 0;
        auth = p + 7;
        u->port = 80;
    }
    else
    {
        su_err(err, errsize, "unsupported URL scheme: %s", url);
        return 0;
    }
    slash = strpbrk(auth, "/?");
    auth_len = slash ? (size_t)(slash - auth) : strlen(auth);
    if (auth_len == 0)
    {
        su_err(err, errsize, "URL has no host: %s", url);
        return 0;
    }
    /* IPv6 literal in brackets or host[:port] */
    if (auth[0] == '[')
    {
        const char *rb = memchr(auth, ']', auth_len);
        if (!rb)
        {
            su_err(err, errsize, "bad IPv6 URL: %s", url);
            return 0;
        }
        host_len = (size_t)(rb - auth + 1);
        if (host_len >= sizeof(u->host))
        {
            su_err(err, errsize, "URL host too long");
            return 0;
        }
        memcpy(u->host, auth, host_len);
        u->host[host_len] = 0;
        if (rb + 1 < auth + auth_len && rb[1] == ':')
            u->port = (unsigned short)atoi(rb + 2);
    }
    else
    {
        const char *colon = memchr(auth, ':', auth_len);
        host_len = colon ? (size_t)(colon - auth) : auth_len;
        if (host_len >= sizeof(u->host))
        {
            su_err(err, errsize, "URL host too long");
            return 0;
        }
        memcpy(u->host, auth, host_len);
        u->host[host_len] = 0;
        if (colon)
            u->port = (unsigned short)atoi(colon + 1);
    }
    if (!u->port)
        u->port = u->https ? 443 : 80;
    if (slash)
        su_copy(u->path, sizeof(u->path), slash);
    else
        su_copy(u->path, sizeof(u->path), "/");
    if (u->path[0] == '?')
    {
        char tmp[4096];
        snprintf(tmp, sizeof(tmp), "/%s", u->path);
        su_copy(u->path, sizeof(u->path), tmp);
    }
    return 1;
}

static int resolve_redirect(const char *base, const char *loc, char *out, size_t size)
{
    if (!loc || !*loc)
        return 0;
    if (su_ci_starts(loc, "http://") || su_ci_starts(loc, "https://"))
    {
        su_copy(out, size, loc);
        return 1;
    }
    if (loc[0] == '/' && loc[1] == '/')
    {
        const char *scheme_end = strstr(base, "://");
        if (!scheme_end)
            return 0;
        snprintf(out, size, "%.*s:%s", (int)(scheme_end - base), base, loc);
        return 1;
    }
    {
        const char *auth = strstr(base, "://");
        const char *after = auth ? auth + 3 : NULL;
        const char *slash = after ? strchr(after, '/') : NULL;
        if (!after)
            return 0;
        if (loc[0] == '/')
        {
            snprintf(out, size, "%.*s%s", (int)(slash ? slash - base : (ptrdiff_t)strlen(base)), base, loc);
            return 1;
        }
        {
            char prefix[2048];
            const char *last;
            if (slash)
            {
                size_t keep = (size_t)(slash - base);
                if (keep >= sizeof(prefix))
                    keep = sizeof(prefix) - 1;
                memcpy(prefix, base, keep);
                prefix[keep] = 0;
                last = strrchr(prefix, '/');
                if (last)
                {
                    prefix[(size_t)(last - prefix) + 1] = 0;
                    snprintf(out, size, "%s%s", prefix, loc);
                    return 1;
                }
            }
            snprintf(out, size, "%s%s", base, loc);
            return 1;
        }
    }
}

static void wide_from_utf8(const char *s, wchar_t *out, size_t outchars)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, (int)outchars);
    if (n <= 0)
        out[0] = 0;
}

static int http_get_common(const char *url0, unsigned char **mem_out, size_t *mem_len,
                           const char *file_path, size_t max_mem,
                           char *err, size_t errsize)
{
    char url[4096];
    HINTERNET hSession = NULL;
    int result = 0;
    int redirects = 0;

    if (mem_out)
    {
        *mem_out = NULL;
        if (mem_len)
            *mem_len = 0;
    }
    su_copy(url, sizeof(url), url0);

    hSession = WinHttpOpen(L"RomsetBOR/1.0 beta 9",
                           WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                           WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession)
    {
        su_err(err, errsize, "WinHttpOpen failed (%lu)", (unsigned long)GetLastError());
        return 0;
    }
    WinHttpSetTimeouts(hSession, 10000, 10000, 20000, 30000);

    for (;;)
    {
        SuUrl u;
        wchar_t whost[256], wpath[4096];
        HINTERNET hConnect = NULL, hRequest = NULL;
        static const wchar_t headers[] =
            L"Accept: application/vnd.github+json\r\nUser-Agent: RomsetBOR/1.0 beta 9\r\n";
        DWORD status = 0, slen = sizeof(status);
        int got = 0;

        if (!parse_url(url, &u, err, errsize))
            break;
        wide_from_utf8(u.host, whost, sizeof(whost) / sizeof(whost[0]));
        wide_from_utf8(u.path, wpath, sizeof(wpath) / sizeof(wpath[0]));
        hConnect = WinHttpConnect(hSession, whost, u.port, 0);
        if (!hConnect)
        {
            su_err(err, errsize, "could not connect to %s (%lu)", u.host, (unsigned long)GetLastError());
            break;
        }
        hRequest = WinHttpOpenRequest(hConnect, L"GET", wpath, NULL,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      u.https ? WINHTTP_FLAG_SECURE : 0);
        if (!hRequest)
        {
            su_err(err, errsize, "WinHttpOpenRequest failed (%lu)", (unsigned long)GetLastError());
            WinHttpCloseHandle(hConnect);
            break;
        }
        if (!WinHttpSendRequest(hRequest, headers, (DWORD)-1L,
                                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(hRequest, NULL))
        {
            su_err(err, errsize, "HTTP request failed for %s (%lu)", url, (unsigned long)GetLastError());
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            break;
        }
        if (!WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen,
                                 WINHTTP_NO_HEADER_INDEX))
        {
            su_err(err, errsize, "could not read HTTP status (%lu)", (unsigned long)GetLastError());
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            break;
        }
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
        {
            DWORD locbytes = 0;
            wchar_t *locw = NULL;
            char loc[4096];
            char next[4096];
            BOOL have;

            WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                NULL, &locbytes, WINHTTP_NO_HEADER_INDEX);
            if (locbytes == 0)
            {
                su_err(err, errsize, "HTTP redirect with no Location for %s", url);
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                break;
            }
            locw = (wchar_t *)malloc(locbytes + sizeof(wchar_t));
            if (!locw)
            {
                su_err(err, errsize, "out of memory");
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                break;
            }
            have = WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                       locw, &locbytes, WINHTTP_NO_HEADER_INDEX);
            locw[locbytes / sizeof(wchar_t)] = 0;
            if (have)
                WideCharToMultiByte(CP_UTF8, 0, locw, -1, loc, sizeof(loc), NULL, NULL);
            else
                loc[0] = 0;
            free(locw);
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            if (++redirects > 6 || !resolve_redirect(url, loc, next, sizeof(next)))
            {
                su_err(err, errsize, "too many or invalid redirects for %s", url);
                break;
            }
            if (su_ci_starts(url, "https://") && su_ci_starts(next, "http://"))
            {
                su_err(err, errsize, "refusing redirect from https to http: %s", next);
                break;
            }
            su_copy(url, sizeof(url), next);
            continue;
        }
        if (status != 200)
        {
            su_err(err, errsize, "HTTP status %lu for %s", (unsigned long)status, url);
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            break;
        }

        if (file_path)
        {
            FILE *f = fopen(file_path, "wb");
            if (!f)
            {
                su_err(err, errsize, "could not create %s", file_path);
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                break;
            }
            for (;;)
            {
                DWORD avail = 0, gotbytes = 0;
                unsigned char chunk[65536];
                if (!WinHttpQueryDataAvailable(hRequest, &avail))
                {
                    su_err(err, errsize, "HTTP read failed (%lu)", (unsigned long)GetLastError());
                    fclose(f);
                    f = NULL;
                    DeleteFileA(file_path);
                    break;
                }
                if (avail == 0)
                {
                    got = 1;
                    break;
                }
                if (avail > sizeof(chunk))
                    avail = sizeof(chunk);
                if (!WinHttpReadData(hRequest, chunk, avail, &gotbytes) || gotbytes == 0)
                {
                    su_err(err, errsize, "HTTP read failed (%lu)", (unsigned long)GetLastError());
                    fclose(f);
                    f = NULL;
                    DeleteFileA(file_path);
                    break;
                }
                if (fwrite(chunk, 1, gotbytes, f) != gotbytes)
                {
                    su_err(err, errsize, "could not write %s", file_path);
                    fclose(f);
                    f = NULL;
                    DeleteFileA(file_path);
                    break;
                }
            }
            if (f && fclose(f) != 0 && got)
            {
                su_err(err, errsize, "could not close %s", file_path);
                got = 0;
                DeleteFileA(file_path);
            }
        }
        else
        {
            SuBuf b;
            memset(&b, 0, sizeof(b));
            for (;;)
            {
                DWORD avail = 0, gotbytes = 0;
                unsigned char chunk[16384];
                if (!WinHttpQueryDataAvailable(hRequest, &avail))
                {
                    su_err(err, errsize, "HTTP read failed (%lu)", (unsigned long)GetLastError());
                    break;
                }
                if (avail == 0)
                {
                    got = 1;
                    break;
                }
                if (avail > sizeof(chunk))
                    avail = sizeof(chunk);
                if (!WinHttpReadData(hRequest, chunk, avail, &gotbytes) || gotbytes == 0)
                {
                    su_err(err, errsize, "HTTP read failed (%lu)", (unsigned long)GetLastError());
                    break;
                }
                if (b.len + gotbytes > max_mem)
                {
                    su_err(err, errsize, "response too large for %s", url);
                    break;
                }
                if (!buf_append(&b, chunk, gotbytes))
                {
                    su_err(err, errsize, "out of memory");
                    break;
                }
            }
            if (got)
            {
                if (mem_out && mem_len)
                {
                    if (!b.data)
                    {
                        b.data = (char *)calloc(1, 1);
                        if (!b.data)
                        {
                            su_err(err, errsize, "out of memory");
                            got = 0;
                        }
                    }
                    if (got)
                    {
                        *mem_out = (unsigned char *)b.data;
                        *mem_len = b.len;
                        b.data = NULL;
                    }
                }
            }
            buf_free(&b);
        }
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        result = got;
        break;
    }
    WinHttpCloseHandle(hSession);
    return result;
}

static int http_get_memory(const char *url, unsigned char **out, size_t *out_len,
                            size_t max_mem, char *err, size_t errsize)
{
    return http_get_common(url, out, out_len, NULL, max_mem, err, errsize);
}

/* ---------------------------------------------------------------- checksums */

static void basename_lower(const char *path, char *out, size_t size)
{
    const char *p = path ? path : "";
    const char *s1 = strrchr(p, '/');
    const char *s2 = strrchr(p, '\\');
    const char *base = p;
    size_t i, n;
    if (s1 && s1 + 1 > base)
        base = s1 + 1;
    if (s2 && s2 + 1 > base)
        base = s2 + 1;
    su_copy(out, size, base);
    n = strlen(out);
    for (i = 0; i < n; i++)
        out[i] = (char)tolower((unsigned char)out[i]);
}

static int parse_sha256sums(const char *text, const char *asset_name, char out[65])
{
    char target[256];
    const char *p = text;

    basename_lower(asset_name, target, sizeof(target));
    while (*p)
    {
        char line[1024];
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char *tok[64];
        int nt = 0;
        char *s;
        const char *hash = NULL;
        char name[512];
        char base[256];

        if (len >= sizeof(line))
            len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = 0;
        s = line;
        if (p == text && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB &&
            (unsigned char)s[2] == 0xBF)
            s += 3;
        while (*s == ' ' || *s == '\t' || *s == '\r')
            s++;
        if (!*s || *s == '#')
        {
            p = nl ? nl + 1 : p + strlen(p);
            continue;
        }
        {
            char *t = s;
            while (*t)
            {
                while (*t == ' ' || *t == '\t' || *t == '\r')
                    t++;
                if (!*t)
                    break;
                if (nt < 64)
                    tok[nt++] = t;
                while (*t && *t != ' ' && *t != '\t' && *t != '\r')
                    t++;
                if (*t)
                    *t++ = 0;
            }
        }
        if (nt >= 2)
        {
            if (su_is_hex64(tok[0]))
            {
                hash = tok[0];
                snprintf(name, sizeof(name), "%s", tok[1]);
                {
                    int k;
                    for (k = 2; k < nt; k++)
                    {
                        size_t cur = strlen(name);
                        if (cur + 1 + strlen(tok[k]) + 1 < sizeof(name))
                        {
                            name[cur] = ' ';
                            strcpy(name + cur + 1, tok[k]);
                        }
                    }
                }
            }
            else if (su_is_hex64(tok[nt - 1]))
            {
                int k;
                hash = tok[nt - 1];
                name[0] = 0;
                for (k = 0; k < nt - 1; k++)
                {
                    size_t cur = strlen(name);
                    if (cur + 1 + strlen(tok[k]) + 1 < sizeof(name))
                    {
                        if (cur)
                            name[cur++] = ' ';
                        strcpy(name + cur, tok[k]);
                    }
                }
            }
        }
        if (hash)
        {
            char *nm = name;
            while (*nm == ' ' || *nm == '\t')
                nm++;
            if (*nm == '*')
                nm++;
            basename_lower(nm, base, sizeof(base));
            if (!strcmp(base, target))
            {
                size_t k;
                for (k = 0; k < 64; k++)
                    out[k] = (char)tolower((unsigned char)hash[k]);
                out[64] = 0;
                return 1;
            }
        }
        p = nl ? nl + 1 : p + strlen(p);
    }
    return 0;
}

static int parse_sha256_file(const char *text, char out[65])
{
    const char *p = text;
    while (*p)
    {
        while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
            p++;
        if (!*p)
            break;
        {
            const char *start = p;
            char tok[128];
            size_t len;
            if (*start == '*')
                start++;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
                p++;
            len = (size_t)(p - start);
            if (len == 64 && len < sizeof(tok))
            {
                size_t k;
                memcpy(tok, start, len);
                tok[len] = 0;
                if (su_is_hex64(tok))
                {
                    for (k = 0; k < 64; k++)
                        out[k] = (char)tolower((unsigned char)tok[k]);
                    out[64] = 0;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int expected_sha256(const SuRelease *rel, const char *asset_name,
                           char out[65], char *err, size_t errsize)
{
    int i;

    for (i = 0; i < rel->asset_count; i++)
    {
        const SuAsset *a = &rel->assets[i];
        if (su_ci_equal(a->name, "SHA256SUMS.txt") || su_ci_equal(a->name, "SHA256SUMS"))
        {
            unsigned char *body = NULL;
            size_t len = 0;
            char herr[512] = "";
            if (!http_get_memory(a->url, &body, &len, 2 * 1024 * 1024, herr, sizeof(herr)))
            {
                su_err(err, errsize, "could not read %s: %s", a->name, herr);
                return 0;
            }
            {
                char *text = (char *)malloc(len + 1);
                int ok = 0;
                if (!text)
                {
                    free(body);
                    su_err(err, errsize, "out of memory");
                    return 0;
                }
                memcpy(text, body, len);
                text[len] = 0;
                free(body);
                ok = parse_sha256sums(text, asset_name, out);
                free(text);
                if (ok)
                    return 1;
            }
        }
    }
    for (i = 0; i < rel->asset_count; i++)
    {
        const SuAsset *a = &rel->assets[i];
        char want[300];
        int match = 0;
        snprintf(want, sizeof(want), "%s.sha256", asset_name);
        if (su_ci_equal(a->name, want))
            match = 1;
        else if (su_ci_ends(a->name, ".sha256"))
        {
            char lower_a[256], lower_b[256];
            size_t k;
            su_copy(lower_a, sizeof(lower_a), a->name);
            su_copy(lower_b, sizeof(lower_b), asset_name);
            for (k = 0; lower_a[k]; k++)
                lower_a[k] = (char)tolower((unsigned char)lower_a[k]);
            for (k = 0; lower_b[k]; k++)
                lower_b[k] = (char)tolower((unsigned char)lower_b[k]);
            if (strstr(lower_a, lower_b))
                match = 1;
        }
        if (match)
        {
            unsigned char *body = NULL;
            size_t len = 0;
            char herr[512] = "";
            if (!http_get_memory(a->url, &body, &len, 1024 * 1024, herr, sizeof(herr)))
            {
                su_err(err, errsize, "could not read %s: %s", a->name, herr);
                return 0;
            }
            {
                char *text = (char *)malloc(len + 1);
                int ok = 0;
                if (!text)
                {
                    free(body);
                    su_err(err, errsize, "out of memory");
                    return 0;
                }
                memcpy(text, body, len);
                text[len] = 0;
                free(body);
                ok = parse_sha256_file(text, out);
                free(text);
                if (ok)
                    return 1;
            }
        }
    }
    su_err(err, errsize,
           "no SHA-256 hash published for %s (refusing to install: add a SHA256SUMS.txt entry or a %s.sha256 asset)",
           asset_name, asset_name);
    return 0;
}

/* ---------------------------------------------------------------- zip */

typedef struct
{
    char *name;
    unsigned int method;
    unsigned long crc;
    unsigned long long csize;
    unsigned long long usize;
    unsigned long long local_off;
} ZipEntry;

static unsigned rd16(const unsigned char *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static unsigned long rd32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static int safe_rel_path(const char *raw, char *out, size_t outsize)
{
    size_t len = strlen(raw), i = 0, o = 0;
    if (len == 0 || len >= outsize)
        return 0;
    if (raw[0] == '/' || raw[0] == '\\')
        return 0;
    while (i < len)
    {
        size_t start = i;
        size_t comp_len;
        while (i < len && raw[i] != '/' && raw[i] != '\\')
            i++;
        comp_len = i - start;
        if (comp_len == 0)
            return 0;
        if (comp_len == 1 && raw[start] == '.')
            return 0;
        if (comp_len == 2 && raw[start] == '.' && raw[start + 1] == '.')
            return 0;
        if (comp_len == 2 && raw[start + 1] == ':')
            return 0;
        if (o + comp_len + 2 >= outsize)
            return 0;
        if (o)
            out[o++] = '/';
        memcpy(out + o, raw + start, comp_len);
        o += comp_len;
        if (i < len)
            i++;
    }
    out[o] = 0;
    if (strchr(out, ':'))
        return 0;
    return o > 0;
}

/* Windows ignores trailing dots and spaces in each path component, so
 * "paks." or "romsetbor.ini " names the same file as the reserved name. */
static void strip_trailing_dots_spaces(char *s)
{
    size_t i, o = 0, n = strlen(s);
    for (i = 0; i < n; i++)
    {
        if (s[i] == '/')
        {
            while (o > 0 && (s[o - 1] == '.' || s[o - 1] == ' '))
                o--;
        }
        s[o++] = s[i];
    }
    while (o > 0 && (s[o - 1] == '.' || s[o - 1] == ' '))
        o--;
    s[o] = 0;
}

static int reserved_payload(const char *rel)
{
    char lower[1024];
    char first[128];
    char base[256];
    size_t i, n, j = 0;
    su_copy(lower, sizeof(lower), rel);
    n = strlen(lower);
    for (i = 0; i < n; i++)
        lower[i] = (char)tolower((unsigned char)lower[i]);
    strip_trailing_dots_spaces(lower);
    n = strlen(lower);
    for (i = 0; i < n && lower[i] != '/'; i++)
        if (j + 1 < sizeof(first))
            first[j++] = lower[i];
    first[j] = 0;
    if (!strcmp(first, "saves") || !strcmp(first, "captures") ||
        !strcmp(first, "openbor") || !strcmp(first, "paks") ||
        !strcmp(first, "games"))
        return 1;
    if (su_ci_ends(lower, ".pak"))
        return 1;
    basename_lower(lower, base, sizeof(base));
    if (!strcmp(base, "romsetbor.ini") || !strcmp(base, "romsetbor_controls.ini"))
        return 1;
    return 0;
}

static int extract_zip(const char *zip_path, const char *stage_dir, char *err, size_t errsize)
{
    FILE *f = NULL;
    long fsize;
    unsigned char *buf = NULL;
    int result = 0;
    long long eocd = -1;
    unsigned total, cd_off, i;
    ZipEntry *entries = NULL;
    char **files = NULL;
    int file_count = 0;
    size_t prefix_len = 0;
    int has_root_exe = 0;

    f = fopen(zip_path, "rb");
    if (!f)
    {
        su_err(err, errsize, "could not open %s", zip_path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize < 22)
    {
        su_err(err, errsize, "not a readable zip file (too small)");
        goto done;
    }
    buf = (unsigned char *)malloc((size_t)fsize);
    if (!buf)
    {
        su_err(err, errsize, "out of memory reading zip");
        goto done;
    }
    if (fread(buf, 1, (size_t)fsize, f) != (size_t)fsize)
    {
        su_err(err, errsize, "could not read %s", zip_path);
        goto done;
    }
    fclose(f);
    f = NULL;

    {
        long long start = (long long)fsize - 22;
        long long limit = start - 65557;
        if (limit < 0)
            limit = 0;
        for (eocd = start; eocd >= limit; eocd--)
        {
            if (rd32(buf + eocd) == 0x06054b50ul)
                break;
        }
        if (eocd < 0)
        {
            su_err(err, errsize, "not a readable zip file (no end record)");
            goto done;
        }
    }
    total = rd16(buf + eocd + 10);
    cd_off = rd32(buf + eocd + 16);
    if (cd_off >= (unsigned)fsize || total > 16384)
    {
        su_err(err, errsize, "not a readable zip file (bad directory)");
        goto done;
    }
    entries = (ZipEntry *)calloc(total ? total : 1, sizeof(ZipEntry));
    if (!entries)
    {
        su_err(err, errsize, "out of memory");
        goto done;
    }
    {
        unsigned long pos = cd_off;
        for (i = 0; i < total; i++)
        {
            unsigned nlen, elen, clen, flags;
            const unsigned char *p;
            if (pos + 46 > (unsigned long)fsize || rd32(buf + pos) != 0x02014b50ul)
            {
                su_err(err, errsize, "corrupt zip central directory");
                goto done;
            }
            p = buf + pos;
            flags = rd16(p + 8);
            nlen = rd16(p + 28);
            elen = rd16(p + 30);
            clen = rd16(p + 32);
            if (flags & 1u)
            {
                su_err(err, errsize, "encrypted zip entries are not supported");
                goto done;
            }
            if (pos + 46 + nlen + elen + clen > (unsigned long)fsize)
            {
                su_err(err, errsize, "corrupt zip central directory");
                goto done;
            }
            entries[i].method = rd16(p + 10);
            entries[i].crc = rd32(p + 16);
            entries[i].csize = rd32(p + 20);
            entries[i].usize = rd32(p + 24);
            entries[i].local_off = rd32(p + 42);
            entries[i].name = (char *)malloc(nlen + 1);
            if (!entries[i].name)
            {
                su_err(err, errsize, "out of memory");
                goto done;
            }
            memcpy(entries[i].name, p + 46, nlen);
            entries[i].name[nlen] = 0;
            pos += 46 + nlen + elen + clen;
        }
    }

    files = (char **)calloc(total ? total : 1, sizeof(char *));
    if (!files)
    {
        su_err(err, errsize, "out of memory");
        goto done;
    }
    for (i = 0; i < total; i++)
    {
        size_t nlen = strlen(entries[i].name);
        char norm[1024];
        if (nlen && (entries[i].name[nlen - 1] == '/' || entries[i].name[nlen - 1] == '\\'))
            continue;
        if (!safe_rel_path(entries[i].name, norm, sizeof(norm)))
        {
            su_err(err, errsize, "unsafe path in the RomsetBOR zip: %s", entries[i].name);
            goto done;
        }
        files[file_count] = (char *)malloc(strlen(norm) + 1);
        if (!files[file_count])
        {
            su_err(err, errsize, "out of memory");
            goto done;
        }
        strcpy(files[file_count], norm);
        file_count++;
    }
    if (file_count == 0)
    {
        su_err(err, errsize, "the downloaded zip is empty");
        goto done;
    }
    for (i = 0; i < (unsigned)file_count; i++)
    {
        if (su_ci_equal(files[i], "romsetbor.exe"))
        {
            has_root_exe = 1;
            break;
        }
    }
    if (!has_root_exe)
    {
        const char *first = strchr(files[0], '/');
        int all_same = first != NULL;
        if (!first)
        {
            su_err(err, errsize, "the engines zip does not contain romsetbor.exe");
            goto done;
        }
        prefix_len = (size_t)(first - files[0]) + 1;
        if (prefix_len >= 512)
        {
            su_err(err, errsize, "the engines zip does not contain romsetbor.exe");
            goto done;
        }
        for (i = 0; i < (unsigned)file_count; i++)
        {
            if (strncmp(files[i], files[0], prefix_len) != 0)
            {
                all_same = 0;
                break;
            }
        }
        if (!all_same)
        {
            su_err(err, errsize, "the engines zip does not contain romsetbor.exe");
            goto done;
        }
        has_root_exe = 0;
        for (i = 0; i < (unsigned)file_count; i++)
        {
            if (su_ci_equal(files[i] + prefix_len, "romsetbor.exe"))
            {
                has_root_exe = 1;
                break;
            }
        }
        if (!has_root_exe)
        {
            su_err(err, errsize, "the engines zip does not contain romsetbor.exe");
            goto done;
        }
    }
    if (!mkdir_p(stage_dir))
    {
        su_err(err, errsize, "could not create staging folder %s", stage_dir);
        goto done;
    }

    /* Build a map from stripped name to entry index while extracting. */
    {
        int fi = 0;
        for (fi = 0; fi < file_count; fi++)
        {
            const char *rel = files[fi] + prefix_len;
            unsigned j;
            const ZipEntry *ent = NULL;
            unsigned char *out = NULL;
            const unsigned char *data;
            char dest[SU_MAX_PATH];
            char parent[SU_MAX_PATH];
            char *slash;

            if (reserved_payload(rel))
            {
                su_err(err, errsize, "update zip tries to touch a protected path: %s", rel);
                goto done;
            }
            for (j = 0; j < total; j++)
            {
                char norm[1024];
                if (safe_rel_path(entries[j].name, norm, sizeof(norm)) &&
                    !strcmp(norm, files[fi]))
                {
                    ent = &entries[j];
                    break;
                }
            }
            if (!ent)
            {
                su_err(err, errsize, "zip entry disappeared: %s", files[fi]);
                goto done;
            }
            if (ent->local_off + 30 > (unsigned long long)fsize)
            {
                su_err(err, errsize, "corrupt zip entry %s", rel);
                goto done;
            }
            {
                const unsigned char *lh = buf + ent->local_off;
                unsigned lnlen, lelen;
                if (rd32(lh) != 0x04034b50ul)
                {
                    su_err(err, errsize, "corrupt zip local header for %s", rel);
                    goto done;
                }
                lnlen = rd16(lh + 26);
                lelen = rd16(lh + 28);
                if (ent->local_off + 30 + lnlen + lelen > (unsigned long long)fsize)
                {
                    su_err(err, errsize, "corrupt zip entry %s", rel);
                    goto done;
                }
                data = lh + 30 + lnlen + lelen;
                if (ent->local_off + 30 + lnlen + lelen + ent->csize > (unsigned long long)fsize)
                {
                    su_err(err, errsize, "corrupt zip entry %s", rel);
                    goto done;
                }
            }
            if (ent->usize > 512u * 1024u * 1024u)
            {
                su_err(err, errsize, "zip entry too large: %s", rel);
                goto done;
            }
            out = (unsigned char *)malloc((size_t)ent->usize + 1);
            if (!out)
            {
                su_err(err, errsize, "out of memory extracting %s", rel);
                goto done;
            }
            if (ent->method == 0)
            {
                if (ent->csize != ent->usize)
                {
                    free(out);
                    su_err(err, errsize, "stored zip entry size mismatch: %s", rel);
                    goto done;
                }
                if (ent->usize)
                    memcpy(out, data, (size_t)ent->usize);
            }
            else if (ent->method == 8)
            {
                z_stream zs;
                int zr;
                memset(&zs, 0, sizeof(zs));
                zs.next_in = (Bytef *)data;
                zs.avail_in = (uInt)ent->csize;
                zs.next_out = out;
                zs.avail_out = (uInt)ent->usize;
                zr = inflateInit2(&zs, -MAX_WBITS);
                if (zr != Z_OK)
                {
                    free(out);
                    su_err(err, errsize, "zlib init failed for %s", rel);
                    goto done;
                }
                zr = inflate(&zs, Z_FINISH);
                inflateEnd(&zs);
                if (zr != Z_STREAM_END || zs.total_out != (uInt)ent->usize)
                {
                    free(out);
                    su_err(err, errsize, "could not inflate %s", rel);
                    goto done;
                }
            }
            else
            {
                free(out);
                su_err(err, errsize, "unsupported zip method %u for %s", ent->method, rel);
                goto done;
            }
            if ((unsigned long)crc32(0, out, (uInt)ent->usize) != ent->crc)
            {
                free(out);
                su_err(err, errsize, "CRC mismatch for %s", rel);
                goto done;
            }
            snprintf(dest, sizeof(dest), "%s\\%s", stage_dir, rel);
            {
                size_t k;
                for (k = 0; dest[k]; k++)
                    if (dest[k] == '/')
                        dest[k] = '\\';
            }
            su_copy(parent, sizeof(parent), dest);
            slash = strrchr(parent, '\\');
            if (slash)
            {
                *slash = 0;
                if (!mkdir_p(parent))
                {
                    free(out);
                    su_err(err, errsize, "could not create %s", parent);
                    goto done;
                }
            }
            {
                FILE *of = fopen(dest, "wb");
                if (!of)
                {
                    free(out);
                    su_err(err, errsize, "could not create %s", dest);
                    goto done;
                }
                if (ent->usize && fwrite(out, 1, (size_t)ent->usize, of) != (size_t)ent->usize)
                {
                    fclose(of);
                    free(out);
                    su_err(err, errsize, "could not write %s", dest);
                    goto done;
                }
                fclose(of);
            }
            free(out);
        }
    }
    {
        char manifest[SU_MAX_PATH];
        FILE *mf;
        int fi;
        snprintf(manifest, sizeof(manifest), "%s\\update_manifest.txt", stage_dir);
        mf = fopen(manifest, "wb");
        if (!mf)
        {
            su_err(err, errsize, "could not write update manifest");
            goto done;
        }
        for (fi = 0; fi < file_count; fi++)
            fprintf(mf, "%s\n", files[fi] + prefix_len);
        fclose(mf);
    }
    result = 1;

done:
    if (f)
        fclose(f);
    free(buf);
    if (entries)
    {
        for (i = 0; i < total; i++)
            free(entries[i].name);
        free(entries);
    }
    if (files)
    {
        int fi;
        for (fi = 0; fi < file_count; fi++)
            free(files[fi]);
        free(files);
    }
    return result;
}

/* ---------------------------------------------------------------- helper */

static void buf_quote_arg(SuBuf *b, const char *arg)
{
    int need = (!*arg);
    const unsigned char *p;
    size_t slashes = 0;

    for (p = (const unsigned char *)arg; *p; p++)
        if (*p == ' ' || *p == '\t' || *p == '"')
            need = 1;
    if (!need)
    {
        buf_append_str(b, arg);
        return;
    }
    buf_append_char(b, '"');
    for (p = (const unsigned char *)arg; *p; p++)
    {
        if (*p == '\\')
            slashes++;
        else if (*p == '"')
        {
            size_t k;
            for (k = 0; k < slashes * 2 + 1; k++)
                buf_append_char(b, '\\');
            buf_append_char(b, '"');
            slashes = 0;
        }
        else
        {
            size_t k;
            for (k = 0; k < slashes; k++)
                buf_append_char(b, '\\');
            slashes = 0;
            buf_append_char(b, (char)*p);
        }
    }
    {
        size_t k;
        for (k = 0; k < slashes * 2; k++)
            buf_append_char(b, '\\');
    }
    buf_append_char(b, '"');
}

static int spawn_updater(const char *exe_dir, const char *stage, const char *rollback,
                         const char *version, int relaunch, int argc, char **argv,
                         char *err, size_t errsize)
{
    char helper[SU_MAX_PATH];
    char backup_root[SU_MAX_PATH];
    char log_path[SU_MAX_PATH];
    char self_exe[SU_MAX_PATH];
    DWORD self_len;
    SuBuf cmd;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    int ok = 0;
    int i;

    snprintf(helper, sizeof(helper), "%s\\romsetbor-updater.exe", exe_dir);
    if (!path_exists(helper))
    {
        su_err(err, errsize, "romsetbor-updater.exe was not found next to the executable");
        return 0;
    }
    snprintf(backup_root, sizeof(backup_root), "%s\\backups\\updates", exe_dir);
    snprintf(log_path, sizeof(log_path), "%s\\backups\\updates\\updater.log", exe_dir);
    self_len = GetModuleFileNameA(NULL, self_exe, (DWORD)sizeof(self_exe));
    if (self_len == 0 || self_len >= sizeof(self_exe))
        su_copy(self_exe, sizeof(self_exe), argv && argc > 0 ? argv[0] : helper);

    memset(&cmd, 0, sizeof(cmd));
    buf_quote_arg(&cmd, helper);
    buf_append_str(&cmd, " --wait-pid ");
    {
        char pidbuf[32];
        snprintf(pidbuf, sizeof(pidbuf), "%lu", (unsigned long)GetCurrentProcessId());
        buf_append_str(&cmd, pidbuf);
    }
    buf_append_str(&cmd, " --target "); buf_quote_arg(&cmd, exe_dir);
    buf_append_str(&cmd, " --log "); buf_quote_arg(&cmd, log_path);
    if (rollback)
    {
        buf_append_str(&cmd, " --rollback "); buf_quote_arg(&cmd, rollback);
    }
    else
    {
        buf_append_str(&cmd, " --stage "); buf_quote_arg(&cmd, stage);
        buf_append_str(&cmd, " --backup-root "); buf_quote_arg(&cmd, backup_root);
        if (version && *version)
        {
            buf_append_str(&cmd, " --version "); buf_quote_arg(&cmd, version);
        }
    }
    if (relaunch)
    {
        buf_append_str(&cmd, " --restart-exe "); buf_quote_arg(&cmd, self_exe);
        for (i = 1; i < argc; i++)
        {
            buf_append_str(&cmd, " --restart-arg ");
            buf_quote_arg(&cmd, argv[i]);
        }
    }
    if (!cmd.data)
    {
        su_err(err, errsize, "out of memory");
        return 0;
    }
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(helper, cmd.data, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, exe_dir, &si, &pi))
    {
        su_err(err, errsize, "could not start romsetbor-updater.exe (error %lu)",
               (unsigned long)GetLastError());
    }
    else
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        ok = 1;
    }
    buf_free(&cmd);
    return ok;
}

/* ---------------------------------------------------------------- signing */

/*
 * Opt-in release signing. While SU_RELEASE_PUBKEY_HEX is empty none of this
 * runs. When it is set, the release must also publish "<asset>.sig": 64 raw
 * bytes r||s, an ECDSA P-256 signature over the SHA-256 digest of the zip.
 * It is checked with BCryptVerifySignature before extraction. A missing,
 * malformed or non-matching signature refuses the install.
 */
#define SU_SIG_BYTES 64
#define SU_PUBKEY_BYTES 64
#define SU_PUBKEY_BLOB_BYTES (8 + SU_PUBKEY_BYTES)
#define SU_STATUS_INVALID_SIGNATURE ((NTSTATUS)0xC000A000L)

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

/* bcrypt.dll is loaded at run time so the build needs no extra link library. */
typedef NTSTATUS (WINAPI *su_bc_open_fn)(BCRYPT_ALG_HANDLE *, LPCWSTR, LPCWSTR, ULONG);
typedef NTSTATUS (WINAPI *su_bc_import_fn)(BCRYPT_ALG_HANDLE, BCRYPT_KEY_HANDLE, LPCWSTR,
                                           BCRYPT_KEY_HANDLE *, PUCHAR, ULONG, ULONG);
typedef NTSTATUS (WINAPI *su_bc_verify_fn)(BCRYPT_KEY_HANDLE, VOID *, PUCHAR, ULONG,
                                           PUCHAR, ULONG, ULONG);
typedef NTSTATUS (WINAPI *su_bc_close_fn)(BCRYPT_ALG_HANDLE, ULONG);
typedef NTSTATUS (WINAPI *su_bc_destroy_fn)(BCRYPT_KEY_HANDLE);

static int su_release_signing_on(void)
{
    return SU_RELEASE_PUBKEY_HEX[0] != '\0';
}

static int hex_to_bytes(const char *hex, unsigned char *out, size_t nbytes)
{
    size_t i;
    if (!hex || strlen(hex) != nbytes * 2)
        return 0;
    for (i = 0; i < nbytes; i++)
    {
        int hi = hexval((unsigned char)hex[2 * i]);
        int lo = hexval((unsigned char)hex[2 * i + 1]);
        if (hi < 0 || lo < 0)
            return 0;
        out[i] = (unsigned char)((hi << 4) | lo);
    }
    return 1;
}

/* Builds a BCRYPT_ECCPUBLIC_BLOB (magic, cbKey, X, Y) from the configured key. */
static int su_build_pubkey_blob(unsigned char blob[SU_PUBKEY_BLOB_BYTES],
                                char *err, size_t errsize)
{
    static const char hexstr[] = SU_RELEASE_PUBKEY_HEX;
    ULONG magic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    ULONG cbkey = SU_PUBKEY_BYTES / 2;

    if (!hex_to_bytes(hexstr, blob + 8, SU_PUBKEY_BYTES))
    {
        su_err(err, errsize,
               "the release signing key in update_pubkey.h is malformed "
               "(expected 128 hex digits); refusing to update");
        return 0;
    }
    memcpy(blob, &magic, sizeof(magic));
    memcpy(blob + 4, &cbkey, sizeof(cbkey));
    return 1;
}

static int fetch_release_signature(const SuRelease *rel, const char *asset_name,
                                   unsigned char sig[SU_SIG_BYTES], char *err, size_t errsize)
{
    char want[300];
    int i;

    snprintf(want, sizeof(want), "%s.sig", asset_name);
    for (i = 0; i < rel->asset_count; i++)
    {
        const SuAsset *a = &rel->assets[i];
        if (su_ci_equal(a->name, want))
        {
            unsigned char *body = NULL;
            size_t len = 0;
            char herr[512] = "";
            int ok;
            if (!http_get_memory(a->url, &body, &len, 4096, herr, sizeof(herr)))
            {
                su_err(err, errsize, "could not read %s: %s", a->name, herr);
                return 0;
            }
            ok = (len == SU_SIG_BYTES);
            if (ok)
                memcpy(sig, body, SU_SIG_BYTES);
            free(body);
            if (!ok)
            {
                su_err(err, errsize,
                       "%s is not a 64-byte ECDSA P-256 signature (refusing to install)",
                       a->name);
                return 0;
            }
            return 1;
        }
    }
    su_err(err, errsize,
           "no release signature published for %s (refusing to install: "
           "release signing is on, the release needs a %s asset)",
           asset_name, want);
    return 0;
}

static int su_verify_release_signature(const unsigned char blob[SU_PUBKEY_BLOB_BYTES],
                                       const char *digest_hex,
                                       const unsigned char sig[SU_SIG_BYTES],
                                       char *err, size_t errsize)
{
    HMODULE lib;
    su_bc_open_fn p_open;
    su_bc_import_fn p_import;
    su_bc_verify_fn p_verify;
    su_bc_close_fn p_close;
    su_bc_destroy_fn p_destroy;
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_KEY_HANDLE key = NULL;
    unsigned char key_blob[SU_PUBKEY_BLOB_BYTES];
    unsigned char digest[32];
    unsigned char sig_copy[SU_SIG_BYTES];
    NTSTATUS status;
    int ok = 0;

    if (!hex_to_bytes(digest_hex, digest, sizeof(digest)))
    {
        su_err(err, errsize, "could not decode the SHA-256 of the download (refusing to install)");
        return 0;
    }
    memcpy(key_blob, blob, sizeof(key_blob));
    memcpy(sig_copy, sig, sizeof(sig_copy));

    lib = LoadLibraryExA("bcrypt.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib)
    {
        su_err(err, errsize, "could not load bcrypt.dll (%lu), refusing to install",
               (unsigned long)GetLastError());
        return 0;
    }
    *(FARPROC *)&p_open = GetProcAddress(lib, "BCryptOpenAlgorithmProvider");
    *(FARPROC *)&p_import = GetProcAddress(lib, "BCryptImportKeyPair");
    *(FARPROC *)&p_verify = GetProcAddress(lib, "BCryptVerifySignature");
    *(FARPROC *)&p_close = GetProcAddress(lib, "BCryptCloseAlgorithmProvider");
    *(FARPROC *)&p_destroy = GetProcAddress(lib, "BCryptDestroyKey");
    if (!p_open || !p_import || !p_verify || !p_close || !p_destroy)
    {
        su_err(err, errsize, "bcrypt.dll lacks the signature functions (refusing to install)");
        goto done;
    }

    status = p_open(&alg, L"ECDSA_P256", NULL, 0);
    if (status < 0)
    {
        su_err(err, errsize, "could not open ECDSA P-256 (0x%08lX), refusing to install",
               (unsigned long)(ULONG)status);
        goto done;
    }
    status = p_import(alg, NULL, L"ECCPUBLIC", &key, key_blob, sizeof(key_blob), 0);
    if (status < 0)
    {
        su_err(err, errsize,
               "the release signing key is not a valid P-256 point (0x%08lX), refusing to install",
               (unsigned long)(ULONG)status);
        goto done;
    }
    status = p_verify(key, NULL, digest, sizeof(digest), sig_copy, sizeof(sig_copy), 0);
    if (status == 0)
        ok = 1;
    else if (status == SU_STATUS_INVALID_SIGNATURE)
        su_err(err, errsize,
               "release signature does not match the download (refusing to install)");
    else
        su_err(err, errsize, "signature check failed (0x%08lX), refusing to install",
               (unsigned long)(ULONG)status);

done:
    if (key && p_destroy)
        p_destroy(key);
    if (alg && p_close)
        p_close(alg, 0);
    FreeLibrary(lib);
    return ok;
}

/* ---------------------------------------------------------------- public */

static int pick_engine_asset(const SuRelease *rel)
{
    /* Release zips that are not the Windows x64 standalone program. */
    static const char *const skip[] = {
        "libretro", "android", "arm64", "aarch64", "linux", "macos",
        "source", "debug"
    };
    int i, win64 = -1, other = -1;
    for (i = 0; i < rel->asset_count; i++)
        if (su_ci_equal(rel->assets[i].name, "romsetbor-windows-x86_64.zip"))
            return i;
    for (i = 0; i < rel->asset_count; i++)
    {
        char lower[256];
        size_t k;
        su_copy(lower, sizeof(lower), rel->assets[i].name);
        for (k = 0; lower[k]; k++)
            lower[k] = (char)tolower((unsigned char)lower[k]);
        if (!su_ci_ends(lower, ".zip"))
            continue;
        for (k = 0; k < sizeof(skip) / sizeof(skip[0]); k++)
            if (strstr(lower, skip[k]))
                break;
        if (k < sizeof(skip) / sizeof(skip[0]))
            continue;
        if (!strstr(lower, "romsetbor") && !strstr(lower, "fartsbor"))
            continue;
        if (su_ci_ends(lower, "win64.zip"))
        {
            if (win64 < 0)
                win64 = i;
        }
        else if (other < 0 &&
                 (strstr(lower, "windows") || strstr(lower, "win64") ||
                  strstr(lower, "x86_64") || strstr(lower, "x64")))
            other = i;
    }
    return win64 >= 0 ? win64 : other;
}

int su_check_update(const char *installed, SuCheck *out)
{
    char base[1024], url[2048], err[512] = "";
    unsigned char *body = NULL;
    size_t len = 0;
    int idx;

    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    su_copy(out->installed, sizeof(out->installed),
            installed && *installed ? installed : su_installed_version());
    if (su_is_studio_launch())
    {
        su_copy(out->error, sizeof(out->error),
                "self-update is disabled when launched from Romset Studio");
        return 0;
    }
    su_api_base(base, sizeof(base));
    snprintf(url, sizeof(url), "%s/repos/%s/releases/latest", base, SU_API_REPO);
    if (!http_get_memory(url, &body, &len, 8 * 1024 * 1024, err, sizeof(err)))
    {
        su_err(out->error, sizeof(out->error), "could not read the RomsetBOR releases: %s", err);
        return 0;
    }
    {
        char *text = (char *)malloc(len + 1);
        int ok;
        if (!text)
        {
            free(body);
            su_err(out->error, sizeof(out->error), "out of memory");
            return 0;
        }
        memcpy(text, body, len);
        text[len] = 0;
        free(body);
        ok = parse_release_json(text, &out->release, out->error, sizeof(out->error));
        free(text);
        if (!ok)
            return 0;
    }
    idx = pick_engine_asset(&out->release);
    if (idx < 0)
    {
        su_err(out->error, sizeof(out->error),
               "the latest RomsetBOR release has no Windows x64 update file "
               "(*win64.zip or romsetbor-windows-x86_64.zip)");
        return 0;
    }
    out->asset_index = idx;
    su_copy(out->asset_name, sizeof(out->asset_name), out->release.assets[idx].name);
    display_tag_version(out->release.tag, out->latest, sizeof(out->latest));
    out->update_available = semver_is_newer(out->installed, out->latest);
    out->ok = 1;
    return 1;
}

int su_install_update(const SuCheck *check, const char *exe_dir, int relaunch,
                      int argc, char **argv, char *err, size_t errsize)
{
    char expected[65];
    char stamp[64];
    char temp_root[SU_MAX_PATH], temp_zip[SU_MAX_PATH], stage_dir[SU_MAX_PATH];
    char dl_err[512] = "";
    char actual[65];
    unsigned char pubkey_blob[SU_PUBKEY_BLOB_BYTES] = {0};
    unsigned char sig[SU_SIG_BYTES] = {0};

    if (err && errsize)
        err[0] = 0;
    if (su_is_studio_launch())
    {
        su_err(err, errsize, "self-update is disabled when launched from Romset Studio");
        return 0;
    }
    if (!check || !check->ok || check->asset_index < 0 ||
        check->asset_index >= check->release.asset_count)
    {
        su_err(err, errsize, "no valid update check result");
        return 0;
    }
    {
        const SuAsset *asset = &check->release.assets[check->asset_index];
        if (!asset->url[0])
        {
            su_err(err, errsize, "the release asset has no download URL");
            return 0;
        }
        if (check->release.asset_count <= 0)
        {
            su_err(err, errsize, "the release has no assets");
            return 0;
        }
    }
    if (!expected_sha256(&check->release, check->asset_name, expected, err, errsize))
        return 0;
    if (su_release_signing_on())
    {
        if (!su_build_pubkey_blob(pubkey_blob, err, errsize) ||
            !fetch_release_signature(&check->release, check->asset_name, sig, err, errsize))
            return 0;
    }

    make_stamp(stamp, sizeof(stamp));
    snprintf(temp_root, sizeof(temp_root), "%s\\updates_tmp", exe_dir);
    if (!mkdir_p(temp_root))
    {
        su_err(err, errsize, "could not create %s", temp_root);
        return 0;
    }
    snprintf(temp_zip, sizeof(temp_zip), "%s\\download-%s.zip", temp_root, stamp);
    snprintf(stage_dir, sizeof(stage_dir), "%s\\stage-%s", temp_root, stamp);
    while (path_exists(stage_dir))
    {
        char more[16];
        size_t n = strlen(stamp);
        snprintf(more, sizeof(more), "%c", (int)('a' + (n % 26)));
        if (strlen(stamp) + 1 < sizeof(stamp))
            strcat(stamp, more);
        snprintf(stage_dir, sizeof(stage_dir), "%s\\stage-%s", temp_root, stamp);
    }

    {
        const SuAsset *asset = &check->release.assets[check->asset_index];
        if (!http_get_common(asset->url, NULL, NULL, temp_zip,
                             0, dl_err, sizeof(dl_err)))
        {
            su_err(err, errsize, "download failed: %s", dl_err);
            DeleteFileA(temp_zip);
            return 0;
        }
    }
    if (!sha256_file(temp_zip, actual))
    {
        su_err(err, errsize, "could not hash downloaded file");
        DeleteFileA(temp_zip);
        return 0;
    }
    if (_stricmp(actual, expected) != 0)
    {
        su_err(err, errsize,
               "SHA-256 mismatch for %s: expected %s, got %s (refusing to install)",
               check->asset_name, expected, actual);
        DeleteFileA(temp_zip);
        return 0;
    }
    if (su_release_signing_on() &&
        !su_verify_release_signature(pubkey_blob, actual, sig, err, errsize))
    {
        DeleteFileA(temp_zip);
        return 0;
    }
    if (!extract_zip(temp_zip, stage_dir, err, errsize))
    {
        DeleteFileA(temp_zip);
        remove_tree(stage_dir);
        return 0;
    }
    DeleteFileA(temp_zip);
    if (!spawn_updater(exe_dir, stage_dir, NULL, check->latest, relaunch,
                       argc, argv, err, errsize))
    {
        remove_tree(stage_dir);
        return 0;
    }
    return 1;
}

void su_latest_backup_name(const char *exe_dir, char *out, size_t size)
{
    char root[SU_MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char best[512] = "";

    if (!out || !size)
        return;
    out[0] = 0;
    snprintf(root, sizeof(root), "%s\\backups\\updates", exe_dir);
    snprintf(root + strlen(root), sizeof(root) - strlen(root), "\\*");
    h = FindFirstFileA(root, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            continue;
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
            continue;
        if (_stricmp(fd.cFileName, "updater.log") == 0)
            continue;
        if (!best[0] || strcmp(fd.cFileName, best) > 0)
            su_copy(best, sizeof(best), fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    if (best[0])
    {
        char full[SU_MAX_PATH];
        snprintf(full, sizeof(full), "%s\\backups\\updates\\%s", exe_dir, best);
        if (path_is_dir(full))
            su_copy(out, size, best);
    }
}

int su_rollback_update(const char *exe_dir, int relaunch, int argc, char **argv,
                       char *err, size_t errsize)
{
    char name[512];
    char backup_dir[SU_MAX_PATH];

    if (err && errsize)
        err[0] = 0;
    if (su_is_studio_launch())
    {
        su_err(err, errsize, "self-update is disabled when launched from Romset Studio");
        return 0;
    }
    su_latest_backup_name(exe_dir, name, sizeof(name));
    if (!name[0])
    {
        su_err(err, errsize, "no update backup found under backups\\updates");
        return 0;
    }
    snprintf(backup_dir, sizeof(backup_dir), "%s\\backups\\updates\\%s", exe_dir, name);
    if (!path_is_dir(backup_dir))
    {
        su_err(err, errsize, "backup folder not found: %s", backup_dir);
        return 0;
    }
    return spawn_updater(exe_dir, NULL, backup_dir, NULL, relaunch, argc, argv, err, errsize);
}

#else /* !_WIN32 */

const char *su_installed_version(void)
{
    return ROMSETBOR_VERSION;
}

void su_set_studio_launch(int forced) { (void)forced; }

int su_is_studio_launch(void)
{
    const char *v = getenv("ROMSET_STUDIO_LAUNCH");
    return v && *v && strcmp(v, "0") != 0;
}

void su_api_base(char *out, size_t size)
{
    const char *v = getenv("ROMSETBOR_UPDATE_API_BASE");
    if (!v || !*v) v = getenv("RS_UPDATE_API_BASE");
    if (!v || !*v) v = SU_API_DEFAULT;
    if (out && size) snprintf(out, size, "%s", v);
}

int su_check_update(const char *installed, SuCheck *out)
{
    if (out)
    {
        memset(out, 0, sizeof(*out));
        if (installed)
            snprintf(out->installed, sizeof(out->installed), "%s", installed);
        snprintf(out->error, sizeof(out->error), "self-update is only implemented on Windows");
    }
    return 0;
}

int su_install_update(const SuCheck *check, const char *exe_dir, int relaunch,
                      int argc, char **argv, char *err, size_t errsize)
{
    (void)check; (void)exe_dir; (void)relaunch; (void)argc; (void)argv;
    if (err && errsize) snprintf(err, errsize, "self-update is only implemented on Windows");
    return 0;
}

int su_rollback_update(const char *exe_dir, int relaunch, int argc, char **argv,
                       char *err, size_t errsize)
{
    (void)exe_dir; (void)relaunch; (void)argc; (void)argv;
    if (err && errsize) snprintf(err, errsize, "self-update is only implemented on Windows");
    return 0;
}

void su_latest_backup_name(const char *exe_dir, char *out, size_t size)
{
    (void)exe_dir;
    if (out && size) out[0] = 0;
}

#endif /* _WIN32 */

#ifndef _WIN32
/* also used by the code below, which every platform builds */
#include <sys/stat.h>
static int path_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}
#endif

/* ---------------------------------------------------------------- config */

static void canonical_key(const char *src, char *dst, size_t size)
{
    size_t n = 0;
    if (!dst || !size)
        return;
    for (; src && *src && n + 1 < size; src++)
    {
        unsigned char c = (unsigned char)*src;
        if (c == '-')
            c = '_';
        dst[n++] = (char)tolower(c);
    }
    dst[n] = 0;
}

int su_save_config_option(const char *config_path, const char *key, int on)
{
    FILE *f;
    char *data = NULL;
    long fsize = 0;
    const char *p, *end;
    char want[128];
    SuBuf out;
    int matched = 0;

    if (!config_path || !*config_path || !key || !*key)
        return 0;
    canonical_key(key, want, sizeof(want));
    f = fopen(config_path, "rb");
    if (!f && path_exists(config_path))
        return 0;
    if (f)
    {
        fseek(f, 0, SEEK_END);
        fsize = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (fsize < 0)
        {
            fclose(f);
            return 0;
        }
        data = (char *)malloc((size_t)fsize + 1);
        if (!data)
        {
            fclose(f);
            return 0;
        }
        if (fsize > 0 && fread(data, 1, (size_t)fsize, f) != (size_t)fsize)
        {
            fclose(f);
            free(data);
            return 0;
        }
        fclose(f);
        data[fsize] = 0;
    }
    memset(&out, 0, sizeof(out));
    p = data ? data : "";
    end = p + (data ? (size_t)fsize : 0);
    while (p < end)
    {
        const char *nl = (const char *)memchr(p, '\n', (size_t)(end - p));
        const char *line_end = nl ? nl : end;
        size_t body_len = (size_t)(line_end - p);
        int has_cr = body_len > 0 && p[body_len - 1] == '\r';
        const char *body = p;
        size_t n = body_len - (has_cr ? 1 : 0);
        int replace = 0;

        if (p == (data ? data : NULL) && n >= 3 &&
            (unsigned char)body[0] == 0xEF && (unsigned char)body[1] == 0xBB &&
            (unsigned char)body[2] == 0xBF)
        {
            body += 3;
            n -= 3;
        }
        {
            size_t start = 0, stop = n;
            const char *eq = NULL;
            size_t k;
            while (start < stop && (body[start] == ' ' || body[start] == '\t'))
                start++;
            if (start < stop && body[start] != '#' && body[start] != ';' &&
                body[start] != '[' && !(start + 1 < stop && body[start] == '/' && body[start + 1] == '/'))
            {
                for (k = start; k < stop; k++)
                    if (body[k] == '=')
                    {
                        eq = body + k;
                        break;
                    }
                if (eq)
                {
                    char kbuf[128], canon[128];
                    size_t klen = (size_t)(eq - body);
                    while (klen > start && (body[klen - 1] == ' ' || body[klen - 1] == '\t'))
                        klen--;
                    {
                        size_t kl = klen - start;
                        if (kl >= sizeof(kbuf))
                            kl = sizeof(kbuf) - 1;
                        memcpy(kbuf, body + start, kl);
                        kbuf[kl] = 0;
                    }
                    canonical_key(kbuf, canon, sizeof(canon));
                    if (!strcmp(canon, want))
                        replace = 1;
                }
            }
        }
        if (replace)
        {
            char line[256];
            snprintf(line, sizeof(line), "%s=%s%s", want, on ? "on" : "off",
                     has_cr ? "\r\n" : (nl ? "\n" : ""));
            if (!buf_append_str(&out, line))
            {
                buf_free(&out);
                free(data);
                return 0;
            }
            matched = 1;
        }
        else
        {
            if (!buf_append(&out, p, (size_t)(line_end - p)) ||
                (nl && !buf_append_char(&out, '\n')))
            {
                buf_free(&out);
                free(data);
                return 0;
            }
        }
        p = nl ? nl + 1 : end;
    }
    if (!matched)
    {
        char line[256];
        if (out.len > 0 && out.data[out.len - 1] != '\n')
        {
            if (!buf_append_str(&out, "\r\n"))
            {
                buf_free(&out);
                free(data);
                return 0;
            }
        }
        snprintf(line, sizeof(line), "%s=%s\n", want, on ? "on" : "off");
        if (!buf_append_str(&out, line))
        {
            buf_free(&out);
            free(data);
            return 0;
        }
    }
    free(data);
    {
        char tmp[2048];
        FILE *w;
        int ok;
        snprintf(tmp, sizeof(tmp), "%s.tmp", config_path);
        w = fopen(tmp, "wb");
        if (!w)
        {
            buf_free(&out);
            return 0;
        }
        ok = out.len == 0 || fwrite(out.data, 1, out.len, w) == out.len;
        if (fclose(w) != 0)
            ok = 0;
        buf_free(&out);
        if (!ok)
        {
            remove(tmp);
            return 0;
        }
#ifdef _WIN32
        if (!MoveFileExA(tmp, config_path, MOVEFILE_REPLACE_EXISTING))
        {
            DeleteFileA(tmp);
            return 0;
        }
#else
        remove(config_path);
        if (rename(tmp, config_path) != 0)
        {
            remove(tmp);
            return 0;
        }
#endif
        return 1;
    }
}
