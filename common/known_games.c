/*
 * RomsetBOR - known-game table lookup (see known_games.h and
 * docs/known-games.md). Everything here only reads files.
 */
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64    /* paks over 2 GiB on 32-bit Unix builds */
#endif

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <sys/types.h>

#include "known_games.h"
#include "detect.h"

/* canonical names for aliases (same list the core uses) */
static const struct { const char *name, *engine; } kg_aliases[] = {
#define OB_ENGINE_ALIASES
#include "engine_table.h"
#undef OB_ENGINE_ALIASES
    { NULL, NULL }
};

static int kg_on = 1;
static char kg_file[2048];

void kg_configure(int enabled, const char *external_file)
{
    kg_on = enabled ? 1 : 0;
    kg_file[0] = 0;
    if (external_file && strlen(external_file) < sizeof(kg_file))
        strcpy(kg_file, external_file);
}

int kg_enabled(void)
{
    return kg_on;
}

/* ------------------------------------------------------------------------ */
/* SHA-256 (FIPS 180-4). The other copies in this tree are private to the    */
/* standalone program, and the libretro core needs one too.                  */
/* ------------------------------------------------------------------------ */

typedef struct
{
    uint32_t h[8];
    uint64_t bytes;
    unsigned char block[64];
} kg_sha;

#define KG_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void kg_sha_block(kg_sha *s, const unsigned char *p)
{
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t w[64], v[8];
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
               ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
    for (i = 16; i < 64; i++)
    {
        uint32_t a = w[i - 15], b = w[i - 2];
        w[i] = w[i - 16] + (KG_ROR(a, 7) ^ KG_ROR(a, 18) ^ (a >> 3)) +
               w[i - 7] + (KG_ROR(b, 17) ^ KG_ROR(b, 19) ^ (b >> 10));
    }
    memcpy(v, s->h, sizeof(v));
    for (i = 0; i < 64; i++)
    {
        uint32_t t1 = v[7] + (KG_ROR(v[4], 6) ^ KG_ROR(v[4], 11) ^ KG_ROR(v[4], 25)) +
                      ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
        uint32_t t2 = (KG_ROR(v[0], 2) ^ KG_ROR(v[0], 13) ^ KG_ROR(v[0], 22)) +
                      ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6];
        v[6] = v[5];
        v[5] = v[4];
        v[4] = v[3] + t1;
        v[3] = v[2];
        v[2] = v[1];
        v[1] = v[0];
        v[0] = t1 + t2;
    }
    for (i = 0; i < 8; i++)
        s->h[i] += v[i];
}

static void kg_sha_init(kg_sha *s)
{
    static const uint32_t iv[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    memcpy(s->h, iv, sizeof(iv));
    s->bytes = 0;
}

static void kg_sha_add(kg_sha *s, const unsigned char *p, size_t n)
{
    while (n)
    {
        size_t used = (size_t)(s->bytes & 63), take = 64 - used;
        if (take > n)
            take = n;
        memcpy(s->block + used, p, take);
        s->bytes += take;
        p += take;
        n -= take;
        if ((s->bytes & 63) == 0)
            kg_sha_block(s, s->block);
    }
}

static void kg_sha_end(kg_sha *s, unsigned char out[32])
{
    uint64_t bits = s->bytes * 8;
    unsigned char pad = 0x80, len[8];
    int i;

    kg_sha_add(s, &pad, 1);
    pad = 0;
    while ((s->bytes & 63) != 56)
        kg_sha_add(s, &pad, 1);
    for (i = 0; i < 8; i++)
        len[i] = (unsigned char)(bits >> (56 - 8 * i));
    kg_sha_add(s, len, 8);
    for (i = 0; i < 32; i++)
        out[i] = (unsigned char)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

/* ------------------------------------------------------------------------ */
/* Fingerprint                                                              */
/* ------------------------------------------------------------------------ */

static int kg_seek(FILE *f, int64_t off, int whence)
{
#ifdef _WIN32
    return _fseeki64(f, off, whence);
#else
    return fseeko(f, (off_t)off, whence);
#endif
}

static int64_t kg_tell(FILE *f)
{
#ifdef _WIN32
    return (int64_t)_ftelli64(f);
#else
    return (int64_t)ftello(f);
#endif
}

static uint32_t kg_rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int kg_fingerprint_file(FILE *f, unsigned char fp[KG_FINGERPRINT_LEN])
{
    unsigned char head[8], tail[4], size_le[8], buf[16384];
    int64_t size;
    uint64_t directory, left;
    kg_sha sha;
    int i;

    /* "PACK", version 0. Read first: it also rejects directories. */
    if (fread(head, 1, sizeof(head), f) != sizeof(head) ||
        memcmp(head, "PACK", 4) != 0 || kg_rd32(head + 4) != 0)
        return 0;
    if (kg_seek(f, 0, SEEK_END) != 0)
        return 0;
    size = kg_tell(f);
    if (size < 13)
        return 0;
    if (kg_seek(f, size - 4, SEEK_SET) != 0 || fread(tail, 1, 4, f) != 4)
        return 0;
    directory = kg_rd32(tail);
    if (directory < 8 || directory >= (uint64_t)size - 4)
        return 0;
    left = (uint64_t)size - 4 - directory;
    if (left > KG_MAX_DIRECTORY || kg_seek(f, (int64_t)directory, SEEK_SET) != 0)
        return 0;

    kg_sha_init(&sha);
    kg_sha_add(&sha, (const unsigned char *)"RBKG1\n", 6);
    for (i = 0; i < 8; i++)
        size_le[i] = (unsigned char)((uint64_t)size >> (8 * i));
    kg_sha_add(&sha, size_le, 8);
    while (left)
    {
        size_t want = left < sizeof(buf) ? (size_t)left : sizeof(buf);
        if (fread(buf, 1, want, f) != want)
            return 0;
        kg_sha_add(&sha, buf, want);
        left -= want;
    }
    kg_sha_end(&sha, fp);
    return 1;
}

int kg_fingerprint(const char *path, unsigned char fp[KG_FINGERPRINT_LEN])
{
    FILE *f;
    int ok;

    if (!path || !path[0] || !fp)
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    ok = kg_fingerprint_file(f, fp);
    fclose(f);
    return ok;
}

/* ------------------------------------------------------------------------ */
/* Lookup                                                                   */
/* ------------------------------------------------------------------------ */

/* printable ASCII only: the title goes into logs and --detect-build JSON */
static void kg_copy_text(char *dst, size_t cap, const char *src)
{
    size_t n = 0;
    for (; src && *src && n + 1 < cap; src++)
    {
        unsigned char c = (unsigned char)*src;
        dst[n++] = (c >= 32 && c < 127) ? (char)c : (c == '\t' ? ' ' : '?');
    }
    while (n && dst[n - 1] == ' ')
        n--;
    dst[n] = 0;
}

static void kg_set_engine(kg_match *out, const char *name)
{
    int i;
    for (i = 0; kg_aliases[i].name; i++)
    {
        const char *a = kg_aliases[i].name, *b = name;
        while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b))
        {
            a++;
            b++;
        }
        if (!*a && !*b)
        {
            name = kg_aliases[i].engine;
            break;
        }
    }
    kg_copy_text(out->engine, sizeof(out->engine), name);
    for (i = 0; out->engine[i]; i++)
        out->engine[i] = (char)tolower((unsigned char)out->engine[i]);
}

static int kg_hex(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* One line: <64 hex digits> <engine|none> [title]. Returns 1 on a well formed
 * line. */
static int kg_parse_line(char *s, unsigned char fp[KG_FINGERPRINT_LEN],
                         char **engine, char **title)
{
    int i;
    char *e;

    while (*s == ' ' || *s == '\t')
        s++;
    for (i = 0; i < KG_FINGERPRINT_LEN; i++)
    {
        int hi = kg_hex((unsigned char)s[0]);
        int lo = hi < 0 ? -1 : kg_hex((unsigned char)s[1]);
        if (lo < 0)
            return 0;
        fp[i] = (unsigned char)(hi * 16 + lo);
        s += 2;
    }
    if (*s != ' ' && *s != '\t')
        return 0;
    while (*s == ' ' || *s == '\t')
        s++;
    for (e = s; *e && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n'; e++)
        if (!isalnum((unsigned char)*e) && *e != '_' &&
            !(*e == '-' && e != s && tolower((unsigned char)e[1]) == 'l' &&
              tolower((unsigned char)e[2]) == 'n' && tolower((unsigned char)e[3]) == 's' &&
              (!e[4] || e[4] == ' ' || e[4] == '\t' || e[4] == '\r' || e[4] == '\n')))
            return 0;
    if (e == s || e - s >= 32)
        return 0;
    *engine = s;
    if (*e)
        *e++ = 0;
    while (*e == ' ' || *e == '\t')
        e++;
    *title = e;
    e += strlen(e);
    while (e > *title && (e[-1] == '\r' || e[-1] == '\n'))
        *--e = 0;
    return 1;
}

/* 1: found, 0: not in the file, -1: the file says "none" for this game.
 * Bad lines are skipped; the last good line for a fingerprint wins. */
static int kg_lookup_file(const unsigned char fp[KG_FINGERPRINT_LEN],
                          const char *path, kg_match *out)
{
    char line[512];
    unsigned char got[KG_FINGERPRINT_LEN];
    FILE *f;
    int result = 0, first = 1, skipping = 0;

    if (!path || !path[0])
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f))
    {
        char *s = line, *engine, *title;
        size_t n = strlen(line);
        int complete = (n && line[n - 1] == '\n') || feof(f);

        if (skipping || !complete)
        {
            /* an over-long line is dropped as a whole */
            skipping = !complete;
            first = 0;
            continue;
        }
        if (first && !memcmp(s, "\xEF\xBB\xBF", n < 3 ? n : 3) && n >= 3)
            s += 3;     /* Notepad's UTF-8 byte order mark */
        first = 0;
        if (!kg_parse_line(s, got, &engine, &title) ||
            memcmp(got, fp, KG_FINGERPRINT_LEN) != 0)
            continue;
        memset(out, 0, sizeof(*out));
        kg_set_engine(out, engine);
        kg_copy_text(out->title, sizeof(out->title), title);
        out->from_file = 1;
        result = strcmp(out->engine, "none") ? 1 : -1;
    }
    fclose(f);
    return result;
}

static const kg_entry *kg_find_builtin(const unsigned char fp[KG_FINGERPRINT_LEN])
{
    size_t lo = 0, hi = kg_table_count;

    while (lo < hi)
    {
        size_t mid = lo + (hi - lo) / 2;
        int c = memcmp(fp, kg_table[mid].fp, KG_FINGERPRINT_LEN);
        if (!c)
            return &kg_table[mid];
        if (c < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return NULL;
}

int kg_lookup(const unsigned char fp[KG_FINGERPRINT_LEN], const char *external_file,
              kg_match *out)
{
    const kg_entry *entry;
    int r;

    memset(out, 0, sizeof(*out));
    r = kg_lookup_file(fp, external_file, out);
    entry = kg_find_builtin(fp);
    if (r)
    {
        if (r < 0)
            memset(out, 0, sizeof(*out));
        else if (entry)
        {
            kg_match built;
            kg_set_engine(&built, entry->engine);
            if (strcmp(built.engine, out->engine))
                memcpy(out->builtin_engine, built.engine, sizeof(out->builtin_engine));
        }
        return r > 0;
    }
    if (!entry)
        return 0;
    kg_set_engine(out, entry->engine);
    kg_copy_text(out->title, sizeof(out->title), entry->title);
    out->flags = entry->flags;
    return 1;
}

int kg_find_for_pak(const char *pak_path, const char *fallback_file, kg_match *out)
{
    unsigned char fp[KG_FINGERPRINT_LEN];
    ob_detect_hints hints;

    memset(out, 0, sizeof(*out));
    if (!kg_on || !kg_fingerprint(pak_path, fp) ||
        !kg_lookup(fp, kg_file[0] ? kg_file : fallback_file, out))
        return KG_NONE;
    /* The user's per-game engine setting (read by the detection code) is
     * stronger than the table. */
    ob_detect_collect_hints(pak_path, pak_path, &hints);
    return hints.override_build ? KG_OVERRIDDEN : KG_MATCH;
}
