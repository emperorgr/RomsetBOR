/*
 * RomsetBOR - game content resolution for .pak files, unpacked folders and
 * single-game ZIP archives.
 *
 * Design notes follow AnyBOR's content-preparation ideas (BSD-3-Clause,
 * Copyright (c) 2026 retrodiv <retrodiv@proton.me>; see CREDITS.md); this is
 * RomsetBOR's own implementation.  ZIP support uses the bundled zlib (raw
 * inflate) and a small central-directory reader.  Only stored and deflated
 * single-disk ZIP files are accepted; encrypted entries, symlinks, unsafe
 * paths, ZIP64 markers and entries beyond the size/entry quotas are rejected.
 * Extraction goes into a staging directory under
 * <save dir>/OpenBOR/zipcache/ and is published by rename with a completion
 * marker.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <sys/stat.h>
#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define fb_c_getpid _getpid
#else
#include <unistd.h>
#define fb_c_getpid getpid
#endif
#include <zlib.h>

#include "fb_content.h"

#ifdef _WIN32
typedef struct _stat64 fb_c_stat_t;
static int fb_c_stat(const char *path, fb_c_stat_t *st) { return _stat64(path, st) == 0; }
#else
typedef struct stat fb_c_stat_t;
static int fb_c_stat(const char *path, fb_c_stat_t *st) { return stat(path, st) == 0; }
#endif

static int fb_c_is_sep(char c) { return c == '/' || c == '\\'; }

static void fb_c_slash(char *s)
{
    for (; s && *s; s++)
        if (*s == '\\')
            *s = '/';
}

static int fb_c_ci_equal(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int fb_c_ends_with_ci(const char *s, const char *suffix)
{
    size_t n = s ? strlen(s) : 0, m = suffix ? strlen(suffix) : 0;
    size_t i;
    if (m > n) return 0;
    s += n - m;
    for (i = 0; i < m; i++)
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)suffix[i]))
            return 0;
    return 1;
}

static int fb_c_ci_prefix(const char *s, const char *prefix)
{
    if (!s || !prefix) return 0;
    while (*prefix)
    {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)prefix))
            return 0;
        s++; prefix++;
    }
    return 1;
}

static const char *fb_c_basename(const char *p)
{
    const char *b = p ? p : "", *q;
    for (q = b; *q; q++)
        if (fb_c_is_sep(*q)) b = q + 1;
    return b;
}

static void fb_c_strip_trailing(char *s)
{
    size_t n = s ? strlen(s) : 0;
    while (n > 1 && fb_c_is_sep(s[n - 1]))
        s[--n] = 0;
}

static int fb_c_exists(const char *path)
{
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int fb_c_is_dir(const char *path)
{
    fb_c_stat_t st;
    return path && fb_c_stat(path, &st) && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int fb_c_file_size(const char *path, uint64_t *size)
{
    fb_c_stat_t st;
    if (!path || !fb_c_stat(path, &st) || (st.st_mode & S_IFMT) == S_IFDIR)
        return 0;
    if (size) *size = (uint64_t)(st.st_size > 0 ? st.st_size : 0);
    return 1;
}

static void fb_c_mkdir1(const char *path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0777);
#endif
}

static int fb_c_mkdir_p(const char *dir)
{
    char tmp[FB_CONTENT_PATH_LEN * 2];
    size_t n, i;
    if (!dir || !dir[0] || strlen(dir) >= sizeof(tmp))
        return 0;
    snprintf(tmp, sizeof(tmp), "%s", dir);
    fb_c_slash(tmp);
    n = strlen(tmp);
    for (i = 1; i < n; i++)
    {
        if (tmp[i] == '/')
        {
            char c = tmp[i];
            tmp[i] = 0;
            if (tmp[0] && !(strlen(tmp) == 2 && tmp[1] == ':'))
                fb_c_mkdir1(tmp);
            tmp[i] = c;
        }
    }
    fb_c_mkdir1(tmp);
    return fb_c_is_dir(dir);
}

static void fb_c_dirname_of(const char *path, char *out, size_t cap)
{
    const char *slash = NULL, *p;
    if (!cap) return;
    if (!path || !path[0]) { out[0] = 0; return; }
    for (p = path; *p; p++)
        if (fb_c_is_sep(*p)) slash = p;
    if (!slash)
    {
        snprintf(out, cap, ".");
        return;
    }
    if (slash == path)
    {
        snprintf(out, cap, "/");
        return;
    }
    {
        size_t n = (size_t)(slash - path);
        if (n >= cap) n = cap - 1;
        memcpy(out, path, n);
        out[n] = 0;
    }
}

static int fb_c_remove_tree(const char *path)
{
    DIR *d;
    struct dirent *e;
    fb_c_stat_t st;
    char full[FB_CONTENT_PATH_LEN * 2];

    if (!path || !path[0])
        return 0;
    if (!fb_c_stat(path, &st))
        return 1;
    if ((st.st_mode & S_IFMT) != S_IFDIR)
    {
        remove(path);
        return !fb_c_exists(path);
    }
    d = opendir(path);
    if (d)
    {
        while ((e = readdir(d)) != NULL)
        {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
                continue;
            if (snprintf(full, sizeof(full), "%s/%s", path, e->d_name) >=
                (int)sizeof(full))
                continue;
            fb_c_remove_tree(full);
        }
        closedir(d);
    }
#ifdef _WIN32
    _rmdir(path);
#else
    rmdir(path);
#endif
    return !fb_c_is_dir(path);
}

static uint64_t fb_c_fnv_update(uint64_t h, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t i;
    for (i = 0; i < len; i++)
    {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

/* Same FNV-1a 64-bit identity as fb_state_pak_hash_file() so existing pak
 * save states stay compatible. */
static uint64_t fb_c_file_hash(const char *path, uint64_t *size_out)
{
    uint64_t h = 1469598103934665603ULL;
    uint64_t total = 0;
    unsigned char buf[65536];
    size_t n;
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f)
    {
        if (size_out) *size_out = 0;
        return 0;
    }
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
    {
        total += n;
        h = fb_c_fnv_update(h, buf, n);
    }
    fclose(f);
    if (h == 0) h = 1;
    if (size_out) *size_out = total;
    return h;
}

/* ------------------------------------------------------------------------ */
/* Unpacked folder identity                                                 */
/* ------------------------------------------------------------------------ */

typedef struct fb_strlist
{
    char **items;
    int count, cap;
} fb_strlist;

static int fb_list_add(fb_strlist *l, const char *s)
{
    char *copy;
    if (l->count == l->cap)
    {
        int nc = l->cap ? l->cap * 2 : 256;
        char **ni = (char **)realloc(l->items, (size_t)nc * sizeof(char *));
        if (!ni) return 0;
        l->items = ni;
        l->cap = nc;
    }
    copy = (char *)malloc(strlen(s) + 1);
    if (!copy) return 0;
    strcpy(copy, s);
    l->items[l->count++] = copy;
    return 1;
}

static void fb_list_free(fb_strlist *l)
{
    int i;
    for (i = 0; i < l->count; i++)
        free(l->items[i]);
    free(l->items);
    memset(l, 0, sizeof(*l));
}

static int fb_collect_files(const char *root, const char *rel, fb_strlist *list,
                            unsigned depth)
{
    char dir[FB_CONTENT_PATH_LEN * 2];
    DIR *d;
    struct dirent *e;
    if (depth > 64) return 0;
    if (rel[0]) snprintf(dir, sizeof(dir), "%s/%s", root, rel);
    else snprintf(dir, sizeof(dir), "%s", root);
    d = opendir(dir);
    if (!d) return 0;
    while ((e = readdir(d)) != NULL)
    {
        char child[2048], full[FB_CONTENT_PATH_LEN * 2];
        fb_c_stat_t st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (snprintf(child, sizeof(child), "%s%s%s", rel, rel[0] ? "/" : "",
                     e->d_name) >= (int)sizeof(child))
            continue;
        if (snprintf(full, sizeof(full), "%s/%s", root, child) >=
            (int)sizeof(full))
            continue;
        if (!fb_c_stat(full, &st))
            continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
        {
            if (!fb_collect_files(root, child, list, depth + 1))
            {
                closedir(d);
                return 0;
            }
        }
        else if (S_ISREG(st.st_mode) || (st.st_mode & S_IFMT) == 0)
        {
            if (!fb_list_add(list, child))
            {
                closedir(d);
                return 0;
            }
        }
    }
    closedir(d);
    return 1;
}

static int fb_cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int fb_folder_hash(const char *root, uint64_t *hash_out, uint64_t *size_out)
{
    fb_strlist list;
    uint64_t h = 1469598103934665603ULL, total = 0;
    unsigned char buf[65536];
    int i;
    memset(&list, 0, sizeof(list));
    if (!fb_collect_files(root, "", &list, 0))
    {
        fb_list_free(&list);
        return 0;
    }
    if (list.count > 1)
        qsort(list.items, (size_t)list.count, sizeof(char *), fb_cmp_str);
    for (i = 0; i < list.count; i++)
    {
        char full[FB_CONTENT_PATH_LEN * 2];
        char low[2048];
        size_t j, n;
        FILE *f;
        snprintf(full, sizeof(full), "%s/%s", root, list.items[i]);
        snprintf(low, sizeof(low), "%s", list.items[i]);
        for (j = 0; low[j]; j++)
            low[j] = (char)tolower((unsigned char)low[j]);
        fb_c_slash(low);
        h = fb_c_fnv_update(h, low, strlen(low) + 1);
        f = fopen(full, "rb");
        if (!f) continue;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        {
            total += n;
            h = fb_c_fnv_update(h, buf, n);
        }
        fclose(f);
    }
    fb_list_free(&list);
    if (h == 0) h = 1;
    *hash_out = h;
    *size_out = total;
    return 1;
}

/* ------------------------------------------------------------------------ */
/* ZIP extraction                                                           */
/* ------------------------------------------------------------------------ */

#define FB_ZIP_NAME_MAX 512
#define FB_ZIP_TOTAL_PATH 2200

typedef struct fb_zip_entry
{
    char name[FB_ZIP_NAME_MAX];
    uint32_t method, crc, flags;
    uint64_t csize, usize;
    uint64_t data_off;
    int is_dir, skip;
} fb_zip_entry;

typedef struct fb_zip_handle
{
    FILE *f;
    uint64_t size;
    uint64_t cd_off;
    uint32_t count;
    fb_zip_entry *entries;
} fb_zip_handle;

static uint32_t fb_rd16(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t fb_rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int fb_fseek64(FILE *f, uint64_t off, int whence)
{
#ifdef _WIN32
    return _fseeki64(f, (__int64)off, whence) == 0;
#else
    return fseeko(f, (off_t)off, whence) == 0;
#endif
}

static uint64_t fb_ftell64(FILE *f)
{
#ifdef _WIN32
    __int64 p = _ftelli64(f);
#else
    off_t p = ftello(f);
#endif
    return p < 0 ? 0 : (uint64_t)p;
}

static int fb_zip_component_ok(const char *s, size_t n)
{
    char stem[16];
    size_t i = 0, k = 0;
    if (!n || n > 255) return 0;
    if (s[n - 1] == '.' || s[n - 1] == ' ') return 0;
    for (i = 0; i < n; i++)
    {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c == 127 || c == ':' || c == '<' || c == '>' ||
            c == '"' || c == '|' || c == '?' || c == '*')
            return 0;
    }
    /* DOS device names are rejected on every host for a portable tree. */
    while (k < n && s[k] != '.' && k + 1 < sizeof(stem))
    {
        unsigned char c = (unsigned char)s[k];
        stem[k] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
        k++;
    }
    while (k && stem[k - 1] == ' ') k--;
    stem[k] = 0;
    if (!strcmp(stem, "CON") || !strcmp(stem, "PRN") || !strcmp(stem, "AUX") ||
        !strcmp(stem, "NUL") || !strcmp(stem, "CONIN$") ||
        !strcmp(stem, "CONOUT$"))
        return 0;
    if ((!strncmp(stem, "COM", 3) || !strncmp(stem, "LPT", 3)) &&
        k == 4 && stem[3] >= '1' && stem[3] <= '9')
        return 0;
    return 1;
}

static int fb_zip_safe_name(const char *in, size_t len, char *out, size_t cap,
                            int *is_dir)
{
    char tmp[FB_ZIP_NAME_MAX];
    size_t i, k = 0, start = 0;
    int dir = 0;

    if (!in || len == 0 || len >= sizeof(tmp) || cap < 2)
        return 0;
    for (i = 0; i < len; i++)
    {
        unsigned char c = (unsigned char)in[i];
        if (c == '\\') c = '/';
        if (c < 32 || c == 127 || c == ':' || c == '<' || c == '>' ||
            c == '"' || c == '|' || c == '?' || c == '*')
            return 0;
        if (c == '/' && k == 0)
            return 0;
        if (c == '/' && k > 0 && tmp[k - 1] == '/')
            return 0;
        tmp[k++] = (char)c;
    }
    if (k && tmp[k - 1] == '/')
    {
        dir = 1;
        k--;
    }
    if (k == 0 || k >= cap)
        return 0;
    for (i = 0; i <= k; i++)
    {
        if (i == k || tmp[i] == '/')
        {
            size_t n = i - start;
            if (n == 0 || (n == 1 && tmp[start] == '.') ||
                (n == 2 && tmp[start] == '.' && tmp[start + 1] == '.'))
                return 0;
            if (!fb_zip_component_ok(tmp + start, n))
                return 0;
            start = i + 1;
        }
    }
    memcpy(out, tmp, k);
    out[k] = 0;
    if (is_dir) *is_dir = dir;
    return 1;
}

static void fb_zip_handle_close(fb_zip_handle *z)
{
    if (!z) return;
    if (z->f) fclose(z->f);
    free(z->entries);
    memset(z, 0, sizeof(*z));
}

static int fb_zip_parse(const char *path, fb_zip_handle *z, char *err, size_t err_cap)
{
    unsigned char *tail = NULL, *cd = NULL;
    unsigned char hdr[30];
    uint64_t tail_len, i;
    long long eocd = -1;
    uint32_t disk, cd_disk, n_disk, n_total, cd_size, cd_off;
    uint64_t total_out = 0;
    unsigned char *p, *cd_end;
    int rc = 0;

    memset(z, 0, sizeof(*z));
    z->f = fopen(path, "rb");
    if (!z->f) { snprintf(err, err_cap, "cannot open zip file"); return 0; }
    if (!fb_fseek64(z->f, 0, SEEK_END)) goto fail;
    z->size = fb_ftell64(z->f);
    if (z->size < 22 || z->size > (4ULL << 30))
    {
        snprintf(err, err_cap, "not a supported zip file");
        goto fail;
    }
    tail_len = z->size < 65557 ? z->size : 65557;
    tail = (unsigned char *)malloc((size_t)tail_len);
    if (!tail) { snprintf(err, err_cap, "out of memory reading zip"); goto fail; }
    if (!fb_fseek64(z->f, z->size - tail_len, SEEK_SET) ||
        fread(tail, 1, (size_t)tail_len, z->f) != (size_t)tail_len)
    {
        snprintf(err, err_cap, "cannot read zip directory");
        goto fail;
    }
    for (i = tail_len - 22 + 1; i-- > 0; )
    {
        if (fb_rd32(tail + i) == 0x06054b50u)
        {
            uint32_t clen = fb_rd16(tail + i + 20);
            if (i + 22 + clen == tail_len)
            {
                eocd = (long long)i;
                break;
            }
        }
    }
    if (eocd < 0)
    {
        snprintf(err, err_cap, "zip end record not found");
        goto fail;
    }
    disk = fb_rd16(tail + eocd + 4);
    cd_disk = fb_rd16(tail + eocd + 6);
    n_disk = fb_rd16(tail + eocd + 8);
    n_total = fb_rd16(tail + eocd + 10);
    cd_size = fb_rd32(tail + eocd + 12);
    cd_off = fb_rd32(tail + eocd + 16);
    if (disk != 0 || cd_disk != 0 || n_disk != n_total ||
        n_total == 0 || n_total > FB_CONTENT_ZIP_MAX_ENTRIES ||
        cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu ||
        n_total == 0xFFFFu)
    {
        snprintf(err, err_cap, "unsupported or empty zip archive");
        goto fail;
    }
    if ((uint64_t)cd_off + cd_size > z->size ||
        (uint64_t)cd_off + cd_size > z->size - 22)
    {
        snprintf(err, err_cap, "zip directory out of range");
        goto fail;
    }
    z->cd_off = cd_off;
    cd = (unsigned char *)malloc(cd_size ? cd_size : 1);
    if (!cd) { snprintf(err, err_cap, "out of memory reading zip directory"); goto fail; }
    if (!fb_fseek64(z->f, cd_off, SEEK_SET) ||
        fread(cd, 1, cd_size, z->f) != cd_size)
    {
        snprintf(err, err_cap, "cannot read zip directory");
        goto fail;
    }
    z->count = n_total;
    z->entries = (fb_zip_entry *)calloc(n_total, sizeof(*z->entries));
    if (!z->entries) { snprintf(err, err_cap, "out of memory reading zip entries"); goto fail; }
    p = cd; cd_end = cd + cd_size;
    for (i = 0; i < n_total; i++)
    {
        uint32_t nlen, elen, clen, extattr, lho;
        const char *rawname;
        fb_zip_entry *e = &z->entries[i];
        int is_dir = 0;
        if ((size_t)(cd_end - p) < 46 || fb_rd32(p) != 0x02014b50u)
        {
            snprintf(err, err_cap, "corrupt zip central directory");
            goto fail;
        }
        e->flags = fb_rd16(p + 8);
        e->method = fb_rd16(p + 10);
        e->crc = fb_rd32(p + 16);
        e->csize = fb_rd32(p + 20);
        e->usize = fb_rd32(p + 24);
        nlen = fb_rd16(p + 28);
        elen = fb_rd16(p + 30);
        clen = fb_rd16(p + 32);
        extattr = fb_rd32(p + 38);
        lho = fb_rd32(p + 42);
        if ((size_t)(cd_end - p) < 46 + (size_t)nlen + elen + clen)
        {
            snprintf(err, err_cap, "corrupt zip central directory");
            goto fail;
        }
        rawname = (const char *)(p + 46);
        p += 46 + nlen + elen + clen;
        if ((e->flags & 1u) || e->method > 8u ||
            (e->method != 0u && e->method != 8u) ||
            e->csize == 0xFFFFFFFFu || e->usize == 0xFFFFFFFFu ||
            lho == 0xFFFFFFFFu || e->usize > FB_CONTENT_ZIP_MAX_FILE ||
            e->usize > FB_CONTENT_ZIP_MAX_TOTAL - total_out ||
            (extattr >> 16) == 0120000u ||
            (((extattr >> 16) & 0170000u) == 0120000u))
        {
            snprintf(err, err_cap, "unsafe or unsupported zip entry");
            goto fail;
        }
        if (e->usize > (1ULL << 20) &&
            (e->csize == 0 || e->usize / e->csize > 1000ULL))
        {
            snprintf(err, err_cap, "zip entry exceeds compression ratio limit");
            goto fail;
        }
        total_out += e->usize;
        if (!fb_zip_safe_name(rawname, nlen, e->name, sizeof(e->name), &is_dir))
        {
            snprintf(err, err_cap, "unsafe zip entry path");
            goto fail;
        }
        e->is_dir = is_dir;
        {
            uint32_t j;
            for (j = 0; j < i; j++)
            {
                if (fb_c_ci_equal(z->entries[j].name, e->name))
                {
                    snprintf(err, err_cap, "duplicate zip entry path");
                    goto fail;
                }
            }
        }
        if (fb_c_ci_prefix(e->name, "__MACOSX/"))
            e->skip = 1;
        if (!e->is_dir)
        {
            uint32_t lnlen, lextra;
            if (!fb_fseek64(z->f, lho, SEEK_SET) ||
                fread(hdr, 1, sizeof(hdr), z->f) != sizeof(hdr) ||
                fb_rd32(hdr) != 0x04034b50u)
            {
                snprintf(err, err_cap, "corrupt zip local header");
                goto fail;
            }
            lnlen = fb_rd16(hdr + 26);
            lextra = fb_rd16(hdr + 28);
            e->data_off = (uint64_t)lho + 30 + lnlen + lextra;
            if (e->data_off > z->size ||
                e->csize > z->size - e->data_off)
            {
                snprintf(err, err_cap, "zip entry data out of range");
                goto fail;
            }
            if (e->method == 0 && e->csize != e->usize)
            {
                snprintf(err, err_cap, "invalid stored zip entry size");
                goto fail;
            }
        }
    }
    rc = 1;
fail:
    free(cd);
    free(tail);
    if (!rc) fb_zip_handle_close(z);
    return rc;
}

static int fb_zip_extract_entry(fb_zip_handle *z, const fb_zip_entry *e,
                                const char *dst, char *err, size_t err_cap)
{
    FILE *out;
    unsigned char inbuf[65536], outbuf[65536];
    uLong crc = crc32(0L, Z_NULL, 0);
    uint64_t wrote = 0;

    if (!fb_fseek64(z->f, e->data_off, SEEK_SET))
    {
        snprintf(err, err_cap, "cannot seek zip entry");
        return 0;
    }
    out = fopen(dst, "wb");
    if (!out)
    {
        snprintf(err, err_cap, "cannot create extracted file");
        return 0;
    }
    if (e->method == 0)
    {
        uint64_t left = e->csize;
        while (left > 0)
        {
            size_t want = left > sizeof(inbuf) ? sizeof(inbuf) : (size_t)left;
            size_t got = fread(inbuf, 1, want, z->f);
            if (got != want)
            {
                snprintf(err, err_cap, "truncated zip entry");
                fclose(out);
                return 0;
            }
            crc = crc32(crc, inbuf, (uInt)got);
            if (fwrite(inbuf, 1, got, out) != got)
            {
                snprintf(err, err_cap, "cannot write extracted file");
                fclose(out);
                return 0;
            }
            wrote += got;
            left -= got;
        }
    }
    else
    {
        z_stream zs;
        int ret;
        uint64_t in_left = e->csize;
        int ended = 0;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)
        {
            snprintf(err, err_cap, "inflate init failed");
            fclose(out);
            return 0;
        }
        while (!ended)
        {
            if (zs.avail_in == 0 && in_left > 0)
            {
                size_t want = in_left > sizeof(inbuf) ? sizeof(inbuf) : (size_t)in_left;
                size_t got = fread(inbuf, 1, want, z->f);
                if (got != want)
                {
                    inflateEnd(&zs);
                    snprintf(err, err_cap, "truncated zip entry");
                    fclose(out);
                    return 0;
                }
                in_left -= got;
                zs.next_in = inbuf;
                zs.avail_in = (uInt)got;
            }
            zs.next_out = outbuf;
            zs.avail_out = (uInt)sizeof(outbuf);
            ret = inflate(&zs, Z_NO_FLUSH);
            if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR)
            {
                inflateEnd(&zs);
                snprintf(err, err_cap, "zip inflate failed");
                fclose(out);
                return 0;
            }
            {
                size_t have = sizeof(outbuf) - zs.avail_out;
                if (have)
                {
                    if (wrote + have > e->usize)
                    {
                        inflateEnd(&zs);
                        snprintf(err, err_cap, "zip entry expands beyond its size");
                        fclose(out);
                        return 0;
                    }
                    crc = crc32(crc, outbuf, (uInt)have);
                    if (fwrite(outbuf, 1, have, out) != have)
                    {
                        inflateEnd(&zs);
                        snprintf(err, err_cap, "cannot write extracted file");
                        fclose(out);
                        return 0;
                    }
                    wrote += have;
                }
            }
            if (ret == Z_STREAM_END)
                ended = 1;
            else if (zs.avail_in == 0 && in_left == 0 && zs.avail_out != 0)
            {
                inflateEnd(&zs);
                snprintf(err, err_cap, "truncated compressed zip entry");
                fclose(out);
                return 0;
            }
        }
        inflateEnd(&zs);
    }
    if (fclose(out) != 0)
    {
        snprintf(err, err_cap, "cannot close extracted file");
        return 0;
    }
    if (wrote != e->usize || crc != (uLong)e->crc)
    {
        snprintf(err, err_cap, "zip entry size or CRC mismatch");
        return 0;
    }
    return 1;
}

static uint64_t fb_dir_size(const char *path, unsigned depth)
{
    DIR *d;
    struct dirent *e;
    uint64_t total = 0;
    if (depth > 64) return 0;
    d = opendir(path);
    if (!d)
    {
        uint64_t sz = 0;
        fb_c_file_size(path, &sz);
        return sz;
    }
    while ((e = readdir(d)) != NULL)
    {
        char full[FB_CONTENT_PATH_LEN * 2];
        fb_c_stat_t st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (snprintf(full, sizeof(full), "%s/%s", path, e->d_name) >=
            (int)sizeof(full))
            continue;
        if (!fb_c_stat(full, &st)) continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
            total += fb_dir_size(full, depth + 1);
        else if (st.st_size > 0)
            total += (uint64_t)st.st_size;
    }
    closedir(d);
    return total;
}

typedef struct fb_cache_entry
{
    char name[256];
    uint64_t size;
    long long mtime;
} fb_cache_entry;

static int fb_cmp_cache(const void *a, const void *b)
{
    const fb_cache_entry *x = (const fb_cache_entry *)a;
    const fb_cache_entry *y = (const fb_cache_entry *)b;
    if (x->mtime != y->mtime) return x->mtime < y->mtime ? -1 : 1;
    return strcmp(x->name, y->name);
}

static void fb_cleanup_zipcache(const char *cache_root, const char *keep)
{
    DIR *d;
    struct dirent *e;
    fb_cache_entry list[FB_CONTENT_ZIP_CACHE_DIRS * 4];
    int n = 0, i;
    uint64_t total = 0;

    if (!cache_root || !cache_root[0]) return;
    d = opendir(cache_root);
    if (!d) return;
    while ((e = readdir(d)) != NULL)
    {
        char full[FB_CONTENT_PATH_LEN * 2];
        fb_c_stat_t st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (snprintf(full, sizeof(full), "%s/%s", cache_root, e->d_name) >=
            (int)sizeof(full))
            continue;
        if (!fb_c_stat(full, &st)) continue;
        if ((st.st_mode & S_IFMT) != S_IFDIR)
            continue;
        if (strstr(e->d_name, ".partial-"))
        {
            /* May belong to another running instance that is still
             * extracting; the owner clears its own staging folder. */
            continue;
        }
        {
            uint64_t sz = fb_dir_size(full, 0);
            if (n < (int)(sizeof(list) / sizeof(list[0])))
            {
                snprintf(list[n].name, sizeof(list[n].name), "%s", e->d_name);
                list[n].size = sz;
                list[n].mtime = (long long)st.st_mtime;
                n++;
                total += sz;
            }
        }
    }
    closedir(d);
    if (n <= 1) return;
    qsort(list, (size_t)n, sizeof(list[0]), fb_cmp_cache);
    for (i = 0; i < n; i++)
    {
        char full[FB_CONTENT_PATH_LEN * 2];
        if (total <= FB_CONTENT_ZIP_CACHE_MAX &&
            (unsigned)n <= FB_CONTENT_ZIP_CACHE_DIRS)
            break;
        if (keep && !strcmp(list[i].name, keep))
            continue;
        snprintf(full, sizeof(full), "%s/%s", cache_root, list[i].name);
        fb_c_remove_tree(full);
        if (total >= list[i].size) total -= list[i].size;
        else total = 0;
        n--;
    }
}

static int fb_marker_valid(const char *cache, uint64_t hash, uint64_t size)
{
    char path[FB_CONTENT_PATH_LEN * 2];
    char line[128], expected[128];
    FILE *f;
    snprintf(path, sizeof(path), "%s/.complete", cache);
    f = fopen(path, "rb");
    if (!f) return 0;
    if (!fgets(line, sizeof(line), f))
    {
        fclose(f);
        return 0;
    }
    fclose(f);
    snprintf(expected, sizeof(expected), "romsetbor-zip-v1 %016llx %llu\n",
             (unsigned long long)hash, (unsigned long long)size);
    return !strcmp(line, expected);
}

/* Finds the single game in an extracted tree.  Returns 1 with rel path and
 * is_folder, 0 on error/ambiguity. */
static int fb_find_game_in_tree(const char *tree, int *is_folder, char *rel,
                                size_t rel_cap, char *err, size_t err_cap)
{
    fb_strlist files;
    int i, pak_count = 0, raw_count = 0;
    char pak_rel[2048] = "", raw_rel[2048] = "";

    memset(&files, 0, sizeof(files));
    if (!fb_collect_files(tree, "", &files, 0))
    {
        fb_list_free(&files);
        snprintf(err, err_cap, "cannot read extracted tree");
        return 0;
    }
    for (i = 0; i < files.count; i++)
    {
        char low[2048];
        size_t n;
        snprintf(low, sizeof(low), "%s", files.items[i]);
        for (n = 0; low[n]; n++)
            low[n] = (char)tolower((unsigned char)low[n]);
        n = strlen(low);
        if (n > 4 && (!strcmp(low + n - 4, ".pak") || !strcmp(low + n - 4, ".spk")))
        {
            pak_count++;
            snprintf(pak_rel, sizeof(pak_rel), "%s", files.items[i]);
        }
        if (n == 15 && !strcmp(low, "data/models.txt"))
        {
            raw_count++;
            raw_rel[0] = 0;
        }
        else if (n > 15 && !strcmp(low + n - 15, "data/models.txt") &&
                 low[n - 16] == '/')
        {
            size_t rn = n - 16;
            raw_count++;
            if (rn >= sizeof(raw_rel)) rn = sizeof(raw_rel) - 1;
            memcpy(raw_rel, files.items[i], rn);
            raw_rel[rn] = 0;
        }
    }
    fb_list_free(&files);
    if (!((pak_count == 1 && raw_count == 0) ||
          (raw_count == 1 && pak_count == 0)))
    {
        snprintf(err, err_cap,
                 "zip must contain exactly one game (.pak or data/ tree), found %d pak(s), %d loose tree(s)",
                 pak_count, raw_count);
        return 0;
    }
    if (raw_count)
    {
        if (raw_rel[0] && snprintf(rel, rel_cap, "%s", raw_rel) >= (int)rel_cap)
        {
            snprintf(err, err_cap, "zip game path too long");
            return 0;
        }
        if (!raw_rel[0]) rel[0] = 0;
        *is_folder = 1;
    }
    else
    {
        if (snprintf(rel, rel_cap, "%s", pak_rel) >= (int)rel_cap)
        {
            snprintf(err, err_cap, "zip game path too long");
            return 0;
        }
        *is_folder = 0;
    }
    return 1;
}

static int fb_zipcache_prepare(const char *path, const char *openbor_root,
                               fb_content_result *out)
{
    fb_zip_handle z;
    char root[FB_CONTENT_PATH_LEN], cache_root[FB_CONTENT_PATH_LEN];
    char cache[FB_CONTENT_PATH_LEN], staging[FB_CONTENT_PATH_LEN];
    char marker[FB_CONTENT_PATH_LEN * 2], err[200] = "";
    uint64_t hash = 0, size = 0;
    int i, have_cache = 0, is_folder = 0;
    char rel[2048];

    snprintf(root, sizeof(root), "%s", openbor_root);
    fb_c_strip_trailing(root);
    hash = fb_c_file_hash(path, &size);
    if (!hash)
    {
        snprintf(out->error, sizeof(out->error), "cannot read zip: %s", path);
        return 0;
    }
    if (snprintf(cache_root, sizeof(cache_root), "%s/zipcache", root) >=
        (int)sizeof(cache_root) || !fb_c_mkdir_p(cache_root))
    {
        snprintf(out->error, sizeof(out->error), "cannot create zip cache directory");
        return 0;
    }
    snprintf(cache, sizeof(cache), "%s/%016llx", cache_root,
             (unsigned long long)hash);
    snprintf(staging, sizeof(staging), "%s.partial-%ld", cache, (long)fb_c_getpid());
    {
        const char *keep = strrchr(cache, '/');
        keep = keep ? keep + 1 : cache;
        fb_cleanup_zipcache(cache_root, keep);
        if (fb_c_is_dir(cache) && fb_marker_valid(cache, hash, size) &&
            fb_find_game_in_tree(cache, &is_folder, rel, sizeof(rel), err, sizeof(err)))
            have_cache = 1;
        if (!have_cache)
        {
            if (fb_c_is_dir(cache))
                fb_c_remove_tree(cache);
            fb_c_remove_tree(staging);
            if (!fb_zip_parse(path, &z, err, sizeof(err)))
            {
                snprintf(out->error, sizeof(out->error), "%s", err);
                return 0;
            }
            if (!fb_c_mkdir_p(staging))
            {
                fb_zip_handle_close(&z);
                snprintf(out->error, sizeof(out->error), "cannot create zip cache staging directory");
                return 0;
            }
            for (i = 0; i < (int)z.count; i++)
            {
                fb_zip_entry *e = &z.entries[i];
                char dst[FB_ZIP_TOTAL_PATH], parent[FB_ZIP_TOTAL_PATH];
                if (e->is_dir || e->skip)
                    continue;
                if (snprintf(dst, sizeof(dst), "%s/%s", staging, e->name) >=
                    (int)sizeof(dst))
                {
                    snprintf(out->error, sizeof(out->error), "zip entry path too long");
                    fb_c_remove_tree(staging);
                    fb_zip_handle_close(&z);
                    return 0;
                }
                fb_c_dirname_of(dst, parent, sizeof(parent));
                if (!fb_c_mkdir_p(parent))
                {
                    snprintf(out->error, sizeof(out->error), "cannot create extracted directory");
                    fb_c_remove_tree(staging);
                    fb_zip_handle_close(&z);
                    return 0;
                }
                if (!fb_zip_extract_entry(&z, e, dst, err, sizeof(err)))
                {
                    snprintf(out->error, sizeof(out->error), "%s", err);
                    fb_c_remove_tree(staging);
                    fb_zip_handle_close(&z);
                    return 0;
                }
            }
            fb_zip_handle_close(&z);
            if (!fb_find_game_in_tree(staging, &is_folder, rel, sizeof(rel),
                                      err, sizeof(err)))
            {
                snprintf(out->error, sizeof(out->error), "%s", err);
                fb_c_remove_tree(staging);
                return 0;
            }
            snprintf(marker, sizeof(marker), "%s/.complete", staging);
            {
                FILE *mf = fopen(marker, "wb");
                char marker_line[128];
                if (!mf)
                {
                    snprintf(out->error, sizeof(out->error), "cannot write zip cache marker");
                    fb_c_remove_tree(staging);
                    return 0;
                }
                snprintf(marker_line, sizeof(marker_line),
                         "romsetbor-zip-v1 %016llx %llu\n",
                         (unsigned long long)hash, (unsigned long long)size);
                if (fputs(marker_line, mf) < 0 || fclose(mf) != 0)
                {
                    snprintf(out->error, sizeof(out->error), "cannot write zip cache marker");
                    fb_c_remove_tree(staging);
                    return 0;
                }
            }
            if (rename(staging, cache) != 0)
            {
                fb_c_remove_tree(cache);
                if (rename(staging, cache) != 0)
                {
                    snprintf(out->error, sizeof(out->error), "cannot publish zip cache");
                    fb_c_remove_tree(staging);
                    return 0;
                }
            }
        }
        if (rel[0])
        {
            int w = snprintf(out->path, sizeof(out->path), "%s/%s", cache, rel);
            if (w < 0 || w >= (int)sizeof(out->path))
            {
                snprintf(out->error, sizeof(out->error), "zip game path too long");
                return 0;
            }
        }
        else
            snprintf(out->path, sizeof(out->path), "%s", cache);
        if (is_folder)
        {
            char base[256];
            snprintf(out->paks_dir, sizeof(out->paks_dir), "%s", out->path);
            snprintf(out->content_hint, sizeof(out->content_hint), "%s", out->path);
            out->is_folder = 1;
            snprintf(base, sizeof(base), "%s", fb_c_basename(out->path));
            if (!base[0] || !strcmp(base, ".")) snprintf(base, sizeof(base), "game");
            if (snprintf(out->pak_path, sizeof(out->pak_path), "%s/%s.pak",
                         out->path, base) >= (int)sizeof(out->pak_path))
                snprintf(out->pak_path, sizeof(out->pak_path), "%s.pak", base);
        }
        else
        {
            char dir[FB_CONTENT_PATH_LEN], hint_dir[FB_CONTENT_PATH_LEN];
            fb_c_dirname_of(out->path, dir, sizeof(dir));
            snprintf(out->paks_dir, sizeof(out->paks_dir), "%s", dir);
            snprintf(out->pak_path, sizeof(out->pak_path), "%s", out->path);
            snprintf(hint_dir, sizeof(hint_dir), "%s", dir);
            if (fb_c_ci_equal(fb_c_basename(dir), "paks"))
                fb_c_dirname_of(dir, hint_dir, sizeof(hint_dir));
            snprintf(out->content_hint, sizeof(out->content_hint), "%s", hint_dir);
            out->is_folder = 0;
        }
        snprintf(out->cache_dir, sizeof(out->cache_dir), "%s", cache);
        snprintf(out->hint_path, sizeof(out->hint_path), "%s", path);
        out->from_zip = 1;
        out->hash = hash;
        out->size = size;
        fb_cleanup_zipcache(cache_root, keep);
    }
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Public resolution                                                        */
/* ------------------------------------------------------------------------ */

static int fb_zip_ext(const char *path)
{
    return path && fb_c_ends_with_ci(path, ".zip");
}

static int fb_zip_magic(const char *path)
{
    unsigned char sig[4];
    FILE *f = path ? fopen(path, "rb") : NULL;
    size_t got;
    if (!f) return 0;
    got = fread(sig, 1, 4, f);
    fclose(f);
    return got == 4 && sig[0] == 'P' && sig[1] == 'K' &&
           ((sig[2] == 3 && sig[3] == 4) || (sig[2] == 5 && sig[3] == 6));
}

int fb_content_resolve(const char *input, const char *openbor_root,
                       fb_content_result *out)
{
    char path[FB_CONTENT_PATH_LEN];
    fb_c_stat_t st;

    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!input || !input[0] || strlen(input) >= sizeof(path))
    {
        snprintf(out->error, sizeof(out->error), "no game content path");
        return 0;
    }
    if (!openbor_root || !openbor_root[0])
    {
        snprintf(out->error, sizeof(out->error), "no writable save directory");
        return 0;
    }
    snprintf(path, sizeof(path), "%s", input);
    fb_c_strip_trailing(path);
    if (!fb_c_stat(path, &st))
    {
        snprintf(out->error, sizeof(out->error), "game content not found: %s", input);
        return 0;
    }
    if ((st.st_mode & S_IFMT) == S_IFDIR)
    {
        char root[FB_CONTENT_PATH_LEN], probe[FB_CONTENT_PATH_LEN * 2];
        char base[256];
        snprintf(root, sizeof(root), "%s", path);
        snprintf(probe, sizeof(probe), "%s/data/models.txt", root);
        if (!fb_c_exists(probe))
        {
            const char *b = fb_c_basename(root);
            if (fb_c_ci_equal(b, "data"))
            {
                char parent[FB_CONTENT_PATH_LEN];
                fb_c_dirname_of(root, parent, sizeof(parent));
                snprintf(probe, sizeof(probe), "%s/models.txt", root);
                if (fb_c_exists(probe))
                {
                    snprintf(root, sizeof(root), "%s", parent);
                }
                else
                {
                    snprintf(out->error, sizeof(out->error),
                             "game folder has no data/models.txt: %s", input);
                    return 0;
                }
            }
            else
            {
                snprintf(out->error, sizeof(out->error),
                         "game folder has no data/models.txt: %s", input);
                return 0;
            }
        }
        snprintf(out->path, sizeof(out->path), "%s", root);
        snprintf(out->paks_dir, sizeof(out->paks_dir), "%s", root);
        snprintf(out->hint_path, sizeof(out->hint_path), "%s", root);
        snprintf(out->content_hint, sizeof(out->content_hint), "%s", root);
        snprintf(base, sizeof(base), "%s", fb_c_basename(root));
        {
            size_t bl = strlen(base);
            if (bl > 4 && fb_c_ends_with_ci(base, ".pak")) base[bl - 4] = 0;
        }
        if (!base[0]) snprintf(base, sizeof(base), "game");
        if (snprintf(out->pak_path, sizeof(out->pak_path), "%s/%s.pak", root, base) >=
            (int)sizeof(out->pak_path))
            snprintf(out->pak_path, sizeof(out->pak_path), "%s.pak", base);
        out->is_folder = 1;
        /* The content identity is hashed lazily, only when a save state is
         * actually saved/loaded or rewind is enabled. */
        out->hash = 0;
        out->size = 0;
        return 1;
    }
    if (fb_zip_ext(path) || fb_zip_magic(path))
        return fb_zipcache_prepare(path, openbor_root, out);

    /* Plain .pak (or other packed OpenBOR content) */
    {
        char dir[FB_CONTENT_PATH_LEN];
        uint64_t size = 0;
        fb_c_dirname_of(path, dir, sizeof(dir));
        if (!fb_c_file_size(path, &size))
        {
            snprintf(out->error, sizeof(out->error), "cannot read game file: %s", input);
            return 0;
        }
        snprintf(out->path, sizeof(out->path), "%s", path);
        snprintf(out->pak_path, sizeof(out->pak_path), "%s", path);
        snprintf(out->paks_dir, sizeof(out->paks_dir), "%s", dir);
        snprintf(out->hint_path, sizeof(out->hint_path), "%s", path);
        snprintf(out->content_hint, sizeof(out->content_hint), "%s", dir);
        out->is_folder = 0;
        out->hash = 0;
        out->size = size;
        return 1;
    }
}

/* Computes the stable save-state identity for content resolved by
 * fb_content_resolve(). Kept lazy because hashing a multi-gigabyte .pak or
 * an unpacked tree on every launch is pure startup cost. */
int fb_content_hash_path(const char *input, const char *resolved, int is_folder,
                         int from_zip, uint64_t *hash, uint64_t *size)
{
    uint64_t sz = 0;
    uint64_t h;
    if (!hash)
        return 0;
    *hash = 0;
    if (size) *size = 0;
    if (is_folder)
    {
        const char *root = (resolved && resolved[0]) ? resolved : input;
        if (!fb_folder_hash(root, &h, &sz))
            return 0;
    }
    else
    {
        const char *path = from_zip ? input : ((resolved && resolved[0]) ? resolved : input);
        h = fb_c_file_hash(path, &sz);
        if (!h)
            return 0;
    }
    *hash = h;
    if (size) *size = sz;
    return 1;
}
