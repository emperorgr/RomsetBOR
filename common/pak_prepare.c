/*
 * RomsetBOR - in-memory pak signature repair and per-game transforms.
 *
 * The PACK damage check follows the rule validated by AnyBOR
 * (anybor_pak_repair.h, Copyright (c) 2026 retrodiv <retrodiv@proton.me>,
 * SPDX-License-Identifier: BSD-3-Clause):
 * a non-standard four-byte signature is repaired only when the rest of the
 * file is an ordinary version-0 PACK with an exhaustive contiguous directory
 * and at least two GIF/PNG image records whose signatures match their declared
 * positions.  Nothing is written back to the source file.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define fb_mkdir1(p) _mkdir(p)
#define fb_unlink(p) _unlink(p)
#else
#include <unistd.h>
#define fb_mkdir1(p) mkdir(p, 0777)
#define fb_unlink(p) unlink(p)
#endif

#include "pak_prepare.h"

#define PAK_MAX_IMAGE (1536ULL * 1024 * 1024)

static uint32_t pak_rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static const char *pak_basename(const char *path)
{
    const char *b = path, *p;
    for (p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            b = p + 1;
    return b;
}

static int pak_ci_equal(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++; b++;
    }
    return !*a && !*b;
}

/* Validate the plain version-0 PACK directory.  When check_anchors is set,
 * also require at least two GIF/PNG records with valid signatures at their
 * declared data positions (the repair rule). */
static int pak_validate_plain(const unsigned char *buf, size_t size, int require_magic,
                              int check_anchors, char *why, size_t why_size)
{
    uint32_t directory, pos;
    uint64_t cursor = 8;
    uint32_t count = 0, anchors = 0;

    if (size < 12 || size > 0xFFFFFFFFu)
        return 0;
    if (require_magic && memcmp(buf, "PACK", 4) != 0)
        return 0;
    if (pak_rd32(buf + 4) != 0)
    {
        if (why) snprintf(why, why_size, "pak version field is not zero");
        return 0;
    }
    directory = pak_rd32(buf + size - 4);
    if (directory <= 8 || directory >= size - 4)
    {
        if (why) snprintf(why, why_size, "bad PACK directory offset");
        return 0;
    }
    pos = directory;
    while (pos < (uint32_t)size - 4)
    {
        uint32_t length, start, sz, n, j;
        unsigned char name[260];
        size_t nlen;
        int kind = 0;
        if ((uint32_t)size - 4 - pos < 12)
            return 0;
        length = pak_rd32(buf + pos);
        start = pak_rd32(buf + pos + 4);
        sz = pak_rd32(buf + pos + 8);
        if (length < 14 || length > 268 || length > (uint32_t)size - 4 - pos)
            return 0;
        n = length - 12;
        memcpy(name, buf + pos + 12, n);
        for (nlen = 0; nlen < n && name[nlen]; nlen++)
            ;
        if (!name[0] || nlen >= n)
            return 0;
        /* Some packers pad the name record with extra NULs; bytes after the
         * terminator are not part of the archive name. */
        for (j = 0; j < nlen; j++)
        {
            if (name[j] < 32 || name[j] == 127)
                return 0;
            if (name[j] >= 'A' && name[j] <= 'Z')
                name[j] = (unsigned char)(name[j] + ('a' - 'A'));
        }
        if (start != cursor || sz > directory - cursor)
            return 0;
        cursor += sz;
        if (++count > 1048576u)
            return 0;
        if (nlen >= 1 && nlen > 4 && !memcmp(name + nlen - 4, ".gif", 4)) kind = 1;
        if (nlen >= 1 && nlen > 4 && !memcmp(name + nlen - 4, ".png", 4)) kind = 2;
        if (kind && anchors < 2)
        {
            size_t bytes = kind == 1 ? 6 : 8;
            const unsigned char *sig;
            if (sz < bytes || (uint64_t)start + bytes > directory)
                return 0;
            sig = buf + start;
            if (kind == 1 && memcmp(sig, "GIF87a", 6) && memcmp(sig, "GIF89a", 6))
                return 0;
            if (kind == 2 && memcmp(sig, "\x89PNG\r\n\x1a\n", 8))
                return 0;
            anchors++;
        }
        pos += length;
    }
    if (cursor != directory)
        return 0;
    if (check_anchors && (count < 2 || anchors < 2))
    {
        if (why) snprintf(why, why_size, "pak has too few image anchors");
        return 0;
    }
    return 1;
}

/* Basic check for an already-valid PACK (non-zero PAK32 format allowed). */
static int pak_validate_basic(const unsigned char *buf, size_t size)
{
    uint32_t directory;
    if (size < 12)
        return 0;
    if (memcmp(buf, "PACK", 4) != 0 && memcmp(buf, "SPAK", 4) != 0)
        return 0;
    if (memcmp(buf, "PACK", 4) == 0 && pak_rd32(buf + 4) != 0)
    {
        /* newer PAK32/PAK64 formats use a nonzero format id; only check the
         * footer points inside the file */
        directory = pak_rd32(buf + size - 4);
        return directory > 8 && directory < size - 4;
    }
    return pak_validate_plain(buf, size, 1, 0, NULL, 0);
}

static int pak_read_all(const char *path, unsigned char **out, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    long long sz;
    unsigned char *buf;
    if (!f)
        return 0;
    if (fseek(f, 0, SEEK_END) != 0)
    {
        fclose(f);
        return 0;
    }
#if defined(_WIN32)
    sz = _ftelli64(f);
#else
    sz = ftello(f);
#endif
    if (sz < 0 || (uint64_t)sz > PAK_MAX_IMAGE)
    {
        fclose(f);
        return 0;
    }
    if (fseek(f, 0, SEEK_SET) != 0)
    {
        fclose(f);
        return 0;
    }
    buf = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1);
    if (!buf)
    {
        fclose(f);
        return 0;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz)
    {
        free(buf);
        fclose(f);
        return 0;
    }
    fclose(f);
    *out = buf;
    *out_len = (size_t)sz;
    return 1;
}

typedef struct pak_ini
{
    int present;
    int have_header;
    uint64_t header;
    int have_range;
    uint64_t range_off;
    uint64_t range_len;
    int word_swap;
    int repair;        /* -1 auto, 0 off, 1 on */
    char error[160];
} pak_ini;

static char *trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static int parse_bool(const char *v, int *out)
{
    if (!v) return 0;
    if (pak_ci_equal(v, "on") || pak_ci_equal(v, "1") || pak_ci_equal(v, "yes") ||
        pak_ci_equal(v, "true") || pak_ci_equal(v, "enabled"))
    { *out = 1; return 1; }
    if (pak_ci_equal(v, "off") || pak_ci_equal(v, "0") || pak_ci_equal(v, "no") ||
        pak_ci_equal(v, "false") || pak_ci_equal(v, "disabled"))
    { *out = 0; return 1; }
    return 0;
}

static int parse_u64(const char *s, uint64_t *out)
{
    char *end = NULL;
    unsigned long long v;
    if (!s || !*s)
        return 0;
    errno = 0;
    v = strtoull(s, &end, 0);
    if (errno || !end || *end)
        return 0;
    *out = (uint64_t)v;
    return 1;
}

static void pak_read_ini(const char *pak_path, pak_ini *ini)
{
    char path[1200];
    FILE *f;
    char line[512];
    memset(ini, 0, sizeof(*ini));
    ini->repair = -1;
    snprintf(path, sizeof(path), "%s.ini", pak_path);
    f = fopen(path, "rb");
    if (!f)
        return;
    ini->present = 1;
    while (fgets(line, sizeof(line), f))
    {
        char *s = line, *eq, *key, *val;
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB &&
            (unsigned char)s[2] == 0xBF)
            s += 3;
        s = trim(s);
        if (!s[0] || s[0] == '#' || s[0] == ';' || s[0] == '[')
            continue;
        eq = strchr(s, '=');
        if (!eq)
        {
            snprintf(ini->error, sizeof(ini->error), "malformed line in %s", path);
            break;
        }
        *eq = 0;
        key = trim(s);
        val = trim(eq + 1);
        if (pak_ci_equal(key, "header") || pak_ci_equal(key, "header_size") ||
            pak_ci_equal(key, "skip") || pak_ci_equal(key, "skip_bytes"))
        {
            if (!parse_u64(val, &ini->header))
            {
                snprintf(ini->error, sizeof(ini->error), "invalid header size in %s", path);
                break;
            }
            ini->have_header = 1;
        }
        else if (pak_ci_equal(key, "range") || pak_ci_equal(key, "byte_range") ||
                 pak_ci_equal(key, "slice"))
        {
            char *comma = strchr(val, ',');
            if (!comma)
            {
                snprintf(ini->error, sizeof(ini->error), "invalid range in %s", path);
                break;
            }
            *comma = 0;
            if (!parse_u64(trim(val), &ini->range_off) ||
                !parse_u64(trim(comma + 1), &ini->range_len))
            {
                snprintf(ini->error, sizeof(ini->error), "invalid range in %s", path);
                break;
            }
            ini->have_range = 1;
        }
        else if (pak_ci_equal(key, "word_swap") || pak_ci_equal(key, "words") ||
                 pak_ci_equal(key, "swap_words") || pak_ci_equal(key, "word_swap32"))
        {
            if (!parse_bool(val, &ini->word_swap))
            {
                snprintf(ini->error, sizeof(ini->error), "invalid word_swap value in %s", path);
                break;
            }
        }
        else if (pak_ci_equal(key, "repair") || pak_ci_equal(key, "fix_magic"))
        {
            if (pak_ci_equal(val, "auto"))
                ini->repair = -1;
            else if (!parse_bool(val, &ini->repair))
            {
                snprintf(ini->error, sizeof(ini->error), "invalid repair value in %s", path);
                break;
            }
        }
        else if (pak_ci_equal(key, "engine") || pak_ci_equal(key, "build"))
        {
            /* reserved for a detection hint; parsed by the caller separately */
        }
        else
        {
            snprintf(ini->error, sizeof(ini->error), "unknown key '%s' in %s", key, path);
            break;
        }
    }
    fclose(f);
}

static int pak_mkdir_p(const char *dir)
{
    char tmp[1024];
    size_t n, i;
    if (!dir || strlen(dir) >= sizeof(tmp))
        return 0;
    snprintf(tmp, sizeof(tmp), "%s", dir);
    n = strlen(tmp);
    for (i = 1; i < n; i++)
    {
        if (tmp[i] == '/' || tmp[i] == '\\')
        {
            char c = tmp[i];
            tmp[i] = 0;
            if (tmp[0])
                fb_mkdir1(tmp);
            tmp[i] = c;
        }
    }
    fb_mkdir1(tmp);
    return 1;
}

int fb_pak_prepare(const char *pak_path, const char *save_root,
                   fb_pak_prepare_result *out)
{
    pak_ini ini;
    unsigned char *src = NULL, *buf = NULL;
    size_t src_len = 0, len = 0;
    uint64_t off = 0;
    int transformed = 0, repaired = 0;
    char msg[256] = "";

    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (!pak_path || !pak_path[0] || strlen(pak_path) >= sizeof(out->path))
        return 0;
    snprintf(out->path, sizeof(out->path), "%s", pak_path);

    pak_read_ini(pak_path, &ini);
    if (ini.error[0])
    {
        snprintf(out->message, sizeof(out->message), "%s", ini.error);
        return 0;
    }

    /* Fast path: a normal already-valid pak with no transform/repair request
     * needs no prepared copy and must not be read into memory (a 2+ GiB pak
     * used to cost a full read/copy and even failed the 1.5 GiB cap). */
    if (!ini.have_header && !ini.have_range && !ini.word_swap)
    {
        unsigned char magic[4];
        size_t got;
        FILE *hf = fopen(pak_path, "rb");
        if (!hf)
        {
            snprintf(out->message, sizeof(out->message), "Cannot read pak: %s", pak_path);
            return 0;
        }
        got = fread(magic, 1, sizeof(magic), hf);
        fclose(hf);
        if (got < sizeof(magic) ||
            !memcmp(magic, "PACK", 4) || !memcmp(magic, "SPAK", 4) ||
            (magic[0] == 0x1D && magic[1] == 0x11 && magic[2] == 0x14 && magic[3] == 0x7F) ||
            (ini.present && ini.repair == 0))
            return 1;
    }

    if (!pak_read_all(pak_path, &src, &src_len))
    {
        snprintf(out->message, sizeof(out->message), "Cannot read pak: %s", pak_path);
        return 0;
    }

    if (ini.have_range)
    {
        if (ini.range_off > src_len || ini.range_len > src_len - ini.range_off)
        {
            free(src);
            snprintf(out->message, sizeof(out->message),
                     "Transform byte_range is outside the pak");
            return 0;
        }
        off = ini.range_off;
        len = (size_t)ini.range_len;
        transformed = 1;
    }
    else if (ini.have_header)
    {
        if (ini.header >= src_len)
        {
            free(src);
            snprintf(out->message, sizeof(out->message),
                     "Transform header size is outside the pak");
            return 0;
        }
        off = ini.header;
        len = src_len - (size_t)ini.header;
        transformed = 1;
    }
    else
    {
        off = 0;
        len = src_len;
    }

    buf = (unsigned char *)malloc(len ? len : 1);
    if (!buf)
    {
        free(src);
        snprintf(out->message, sizeof(out->message), "Out of memory preparing pak");
        return 0;
    }
    if (len)
        memcpy(buf, src + off, len);
    free(src);
    src = NULL;

    if (ini.word_swap)
    {
        size_t i;
        for (i = 0; i + 4 <= len; i += 4)
        {
            unsigned char a = buf[i], b = buf[i + 1];
            buf[i] = buf[i + 3];
            buf[i + 1] = buf[i + 2];
            buf[i + 2] = b;
            buf[i + 3] = a;
        }
        transformed = 1;
    }

    /* Auto-repair a damaged PACK magic after the transform. The known
     * Streets of Rage X magic is accepted by the bundled engines and is not
     * damage; leave it untouched (and never materialise a copy for it). */
    if (ini.repair != 0 && len >= 12 && memcmp(buf, "PACK", 4) != 0 &&
        memcmp(buf, "SPAK", 4) != 0 &&
        !(buf[0] == 0x1D && buf[1] == 0x11 && buf[2] == 0x14 && buf[3] == 0x7F))
    {
        if (pak_validate_plain(buf, len, 0, 1, NULL, 0) &&
            (ini.repair == 1 || pak_rd32(buf + 4) == 0))
        {
            memcpy(buf, "PACK", 4);
            repaired = 1;
        }
    }

    if (transformed || repaired)
    {
        if (!pak_validate_basic(buf, len))
        {
            free(buf);
            snprintf(out->message, sizeof(out->message),
                     "Prepared pak failed PACK validation");
            return 0;
        }
    }
    else
    {
        /* Nothing to do; keep the original file untouched. */
        free(buf);
        return 1;
    }

    {
        char dir[1024], path[1200], tmp[1280];
        uint64_t h = 1469598103934665603ULL;
        size_t i;
        FILE *f;
        /* stable name from the resulting image: length + FNV64 */
        for (i = 0; i < len; i++)
        {
            h ^= buf[i];
            h *= 1099511628211ULL;
        }
        if (h == 0) h = 1;
        if (!save_root || !save_root[0])
        {
            free(buf);
            snprintf(out->message, sizeof(out->message),
                     "No writable save root for the prepared pak cache");
            return 0;
        }
        snprintf(dir, sizeof(dir), "%s/pakcache/%016llx",
                 save_root, (unsigned long long)h);
        pak_mkdir_p(dir);
        snprintf(path, sizeof(path), "%s/%s", dir, pak_basename(pak_path));
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        f = fopen(tmp, "wb");
        if (!f)
        {
            free(buf);
            snprintf(out->message, sizeof(out->message),
                     "Cannot write prepared pak cache under %s", dir);
            return 0;
        }
        if (fwrite(buf, 1, len, f) != len || fflush(f) != 0)
        {
            fclose(f);
            fb_unlink(tmp);
            free(buf);
            snprintf(out->message, sizeof(out->message),
                     "Cannot write prepared pak cache");
            return 0;
        }
        fclose(f);
        fb_unlink(path);
        if (rename(tmp, path) != 0)
        {
            /* Windows rename fails when destination exists; try remove+copy */
            fb_unlink(path);
            if (rename(tmp, path) != 0)
            {
                fb_unlink(tmp);
                free(buf);
                snprintf(out->message, sizeof(out->message),
                         "Cannot publish prepared pak cache");
                return 0;
            }
        }
        snprintf(out->path, sizeof(out->path), "%s", path);
        out->prepared = 1;
        out->repaired = repaired;
        out->transformed = transformed;
        if (repaired && transformed)
            snprintf(msg, sizeof(msg), "pak transform + PACK magic repair (cached copy)");
        else if (repaired)
            snprintf(msg, sizeof(msg), "PACK magic repaired in memory (cached copy)");
        else
            snprintf(msg, sizeof(msg), "pak transform applied (cached copy)");
        snprintf(out->message, sizeof(out->message), "%s", msg);
    }
    free(buf);
    return 1;
}
