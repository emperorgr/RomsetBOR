/*
 * OpenBOR multi-engine libretro core - engine version detection.
 *
 * Reads a .pak or an unpacked game folder independently of any engine and
 * collects what the mod uses: models.txt / levels.txt commands, the commands
 * of every model and level file they reference, menu/video/lifebar commands,
 * and from the scripts the builtin functions, openborconstant() names and
 * quoted property/variant names. Each engine's vocabulary (detect_tables.h,
 * generated from the engine sources) tells which of those it does not know.
 *
 * The engine with the fewest fatal-risk unknowns and then the fewest unknown
 * items wins; on a tie the NEWEST engine is chosen (the oldest with
 * --auto-legacy). A nearby OpenBorLog.txt / OpenBOR .exe / build tag in the
 * file name is a strong hint and wins when that engine is acceptable.
 *
 * Adapted from the original release detection code by the FartsBOR project.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>

#include "detect.h"
#include "detect_tables.h"
#include "ob_json.h"

/* 64-bit seeks: a PAK above 2 GiB cannot be described with long/ftell on
 * Windows (long is 32-bit even on x64). */
#if defined(_WIN32)
#define ob_fseek _fseeki64
#define ob_ftell _ftelli64
typedef struct _stat64 ob_stat_t;
static int ob_stat(const char *path, ob_stat_t *st) { return _stat64(path, st) == 0; }
#else
#define ob_fseek fseeko
#define ob_ftell ftello
typedef struct stat ob_stat_t;
static int ob_stat(const char *path, ob_stat_t *st) { return stat(path, st) == 0; }
#endif

#define MAX_TOKENS   65536
#define MAX_FILES    16384
#define MAX_NAME     1024
#define HINT_UNKNOWN_TOLERANCE 5

enum { CAT_MODELSTXT, CAT_MODEL, CAT_LEVEL, CAT_LEVELORDER,
       CAT_BUILTIN, CAT_CONST, CAT_PROP, CAT_MENU, CAT_COUNT };

static const char *const cat_names[CAT_COUNT] = {
    "models.txt command", "model command", "level command",
    "levels.txt command", "script function", "script constant",
    "script property", "menu/video command"
};

typedef struct { char *name; uint32_t start, size; uint32_t part; } pak_entry;

typedef struct
{
    FILE *f, *f2; /* f2: "<pak>.001" of a split Final Fight LNS pak */
    pak_entry *entries;
    int count;
    uint32_t shift;
} pak_t;

typedef struct
{
    int folder;
    pak_t pak;
    char root[MAX_NAME];
    char **files;
    int count, cap;
} detect_source;

typedef struct
{
    unsigned char cat;
    char *tok;
    char *file;
    int line;
    int count;
} token_t;

typedef struct
{
    token_t *tokens;
    int count, cap;

    char **files;          /* text/script files queued for scanning */
    unsigned char *fcat;
    int nfiles, fcap;

    char **userfuncs;      /* functions defined by the mod's scripts */
    int nuser, ucap;

    int *buckets;          /* token dedup hash: index + 1, 0 = empty */
    int *next;
    int nbuckets;

    int fab_calls;         /* calls of FAB extension functions (fab_*, sab_*) */
    int video_wxh;         /* video.txt uses "video WxH" */
    int inline_script;
    int webm_files;
    int text_files;
    int script_files;

    char curfile[MAX_NAME];
    int curline;
} scan_t;

/* ------------------------------------------------------------------------ */
/* Small helpers                                                            */
/* ------------------------------------------------------------------------ */

static char *xstrdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = (char *)malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static void normalize_path(char *p)
{
    for (; *p; p++)
    {
        if (*p == '\\') *p = '/';
        *p = (char)tolower((unsigned char)*p);
    }
}

static int ci_equal(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int ci_ends_with(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    size_t i;
    if (m > n) return 0;
    s += n - m;
    for (i = 0; i < m; i++)
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)suffix[i]))
            return 0;
    return 1;
}

static const char *ci_strstr(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return hay;
    for (; *hay; hay++)
    {
        size_t i;
        for (i = 0; i < n; i++)
            if (!hay[i] || tolower((unsigned char)hay[i]) != tolower((unsigned char)needle[i]))
                break;
        if (i == n) return hay;
    }
    return NULL;
}

static const char *path_basename(const char *p)
{
    const char *b = p, *q;
    for (q = p; *q; q++)
        if (*q == '/' || *q == '\\') b = q + 1;
    return b;
}

static void path_dirname(const char *p, char *out, size_t size)
{
    const char *b = path_basename(p);
    size_t n = (size_t)(b - p);
    while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\')) n--;
    if (n >= size) n = size - 1;
    memcpy(out, p, n);
    out[n] = 0;
    if (!out[0]) snprintf(out, size, ".");
}

static void path_stem(const char *p, char *out, size_t size)
{
    const char *b = path_basename(p);
    const char *dot = strrchr(b, '.');
    size_t n = dot && dot != b ? (size_t)(dot - b) : strlen(b);
    if (n >= size) n = size - 1;
    memcpy(out, b, n);
    out[n] = 0;
}

static uint64_t fnv1a(uint64_t h, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t i;
    if (!h) h = 1469598103934665603ULL;
    for (i = 0; i < n; i++)
    {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static char *read_disk_file(const char *path, size_t max_size, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    long size;
    char *buf;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0)
    {
        fclose(f);
        return NULL;
    }
    rewind(f);
    if (max_size && (size_t)size > max_size) size = (long)max_size;
    buf = (char *)malloc((size_t)size + 1);
    if (!buf)
    {
        fclose(f);
        return NULL;
    }
    if (size && fread(buf, 1, (size_t)size, f) != (size_t)size)
    {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[size] = 0;
    fclose(f);
    if (out_size) *out_size = (size_t)size;
    return buf;
}

/* ------------------------------------------------------------------------ */
/* .pak reader                                                              */
/* ------------------------------------------------------------------------ */

static uint32_t rd32(const unsigned char *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

/* Signature check used to confirm a biased-offset pak (Knights Of Valour). */
static int pak_signature_matches(FILE *f, long long off, const char *name)
{
    unsigned char m[8];
    const char *dot = strrchr(name, '.');
    const unsigned char *sig = NULL;
    size_t n = 0;
    if (!dot) return 0;
    dot++;
    if (ci_equal(dot, "gif")) { sig = (const unsigned char *)"GIF8"; n = 4; }
    else if (ci_equal(dot, "png")) { sig = (const unsigned char *)"\x89PNG\r\n\x1a\n"; n = 8; }
    else if (ci_equal(dot, "ogg")) { sig = (const unsigned char *)"OggS"; n = 4; }
    else if (ci_equal(dot, "wav")) { sig = (const unsigned char *)"RIFF"; n = 4; }
    else if (ci_equal(dot, "bmp")) { sig = (const unsigned char *)"BM"; n = 2; }
    else if (ci_equal(dot, "jpg") || ci_equal(dot, "jpeg"))
    {
        sig = (const unsigned char *)"\xff\xd8\xff"; n = 3;
    }
    if (!sig) return 0;
    if (ob_fseek(f, off, SEEK_SET) || fread(m, 1, n, f) != n) return 0;
    return memcmp(m, sig, n) == 0;
}

/* Append the entries of "<pak>.001". */
static void pak_open_split(pak_t *pak, const char *path)
{
    char partname[2048], name[1024];
    unsigned char b[12];
    long long size, pos;

    snprintf(partname, sizeof(partname), "%s.001", path);
    pak->f2 = fopen(partname, "rb");
    if (!pak->f2) return;
    if (ob_fseek(pak->f2, -4, SEEK_END) || (size = ob_ftell(pak->f2) + 4) < 12 ||
        fread(b, 1, 4, pak->f2) != 4)
        return;
    pos = rd32(b);
    if (pos < 8 || pos >= size || ob_fseek(pak->f2, pos, SEEK_SET))
        return;
    while (pos + 12 < size - 4 && pak->count < 1000000)
    {
        uint32_t len;
        size_t nlen;
        if (fread(b, 1, 12, pak->f2) != 12) break;
        len = rd32(b);
        if (len <= 12 || len > 12 + sizeof(name)) break;
        nlen = len - 12;
        if (fread(name, 1, nlen, pak->f2) != nlen) break;
        name[nlen - 1] = 0;
        pos += len;
        if ((pak->count & 1023) == 0)
        {
            pak_entry *n = (pak_entry *)realloc(pak->entries,
                                                (pak->count + 1024) * sizeof(pak_entry));
            if (!n) break;
            pak->entries = n;
        }
        normalize_path(name);
        pak->entries[pak->count].name = xstrdup(name);
        pak->entries[pak->count].start = rd32(b + 4);
        pak->entries[pak->count].size = rd32(b + 8);
        pak->entries[pak->count].part = 1;
        pak->count++;
    }
}

static int pak_open(pak_t *pak, const char *path)
{
    unsigned char hdr[8], b[12];
    long long size, pos;
    uint32_t dir;

    memset(pak, 0, sizeof(*pak));
    pak->f = fopen(path, "rb");
    if (!pak->f) return 0;
    if (fread(hdr, 1, 8, pak->f) != 8 ||
        (memcmp(hdr, "PACK", 4) && memcmp(hdr, "\x1d\x11\x14\x7f", 4)) ||
        (rd32(hdr + 4) != 0 && rd32(hdr + 4) != 0x00010100))
        goto fail;
    if (ob_fseek(pak->f, -4, SEEK_END) || (size = ob_ftell(pak->f) + 4) < 12)
        goto fail;
    if (fread(b, 1, 4, pak->f) != 4)
        goto fail;
    dir = rd32(b);
    if (dir < 8 || (long long)dir >= size || ob_fseek(pak->f, (long long)dir, SEEK_SET))
        goto fail;

    /* Some tools added a constant bias to every data offset (the first file
     * still starts at byte 8). Detect it from the first table entry; when the
     * stored offset is still inside the file, confirm it with the first file's
     * signature at offset 8 (Knights Of Valour adds 0x220d9, smaller than the
     * file size). */
    {
        uint32_t first_start = 0, first_len = 0;
        if (ob_fseek(pak->f, (long long)dir, SEEK_SET) == 0 && fread(b, 1, 12, pak->f) == 12)
        {
            first_len = rd32(b);
            first_start = rd32(b + 4);
        }
        if (first_start > 8)
        {
            int biased = (long long)first_start > size;
            if (!biased && first_len > 12 && first_len <= 12 + 1024)
            {
                char fname[1024];
                size_t nlen = (size_t)first_len - 12;
                if (fread(fname, 1, nlen, pak->f) == nlen)
                {
                    fname[nlen - 1] = 0;
                    biased = pak_signature_matches(pak->f, 8, fname)
                        && !pak_signature_matches(pak->f, (long long)first_start, fname);
                }
            }
            if (biased)
                pak->shift = first_start - 8;
        }
        if (ob_fseek(pak->f, (long long)dir, SEEK_SET) != 0)
            goto fail;
    }

    pos = dir;
    while (pos + 12 < size - 4 && pak->count < 1000000)
    {
        uint32_t len, start, fsize;
        char name[1024];
        size_t nlen;

        if (fread(b, 1, 12, pak->f) != 12) break;
        len = rd32(b); start = rd32(b + 4); fsize = rd32(b + 8);
        if (len <= 12 || len > 12 + sizeof(name)) break;
        if (pak->shift)
        {
            if (start < pak->shift) break;
            start -= pak->shift;
        }
        nlen = len - 12;
        if (fread(name, 1, nlen, pak->f) != nlen) break;
        name[nlen - 1] = 0;
        name[strnlen(name, nlen)] = 0;
        pos += len;

        if ((pak->count & 1023) == 0)
        {
            pak_entry *n = (pak_entry *)realloc(pak->entries,
                                                (pak->count + 1024) * sizeof(pak_entry));
            if (!n) break;
            pak->entries = n;
        }
        normalize_path(name);
        pak->entries[pak->count].name = xstrdup(name);
        pak->entries[pak->count].start = start;
        pak->entries[pak->count].size = fsize;
        pak->entries[pak->count].part = 0;
        pak->count++;
    }
    if (rd32(hdr + 4) == 0x00010100)
        pak_open_split(pak, path);
    return pak->count > 0;

fail:
    fclose(pak->f);
    pak->f = NULL;
    return 0;
}

static void pak_close(pak_t *pak)
{
    int i;
    for (i = 0; i < pak->count; i++) free(pak->entries[i].name);
    free(pak->entries);
    if (pak->f) fclose(pak->f);
    if (pak->f2) fclose(pak->f2);
    memset(pak, 0, sizeof(*pak));
}

static char *pak_read(pak_t *pak, const char *path)
{
    char want[1024];
    int i;

    snprintf(want, sizeof(want), "%s", path);
    normalize_path(want);
    for (i = 0; i < pak->count; i++)
    {
        if (strcmp(pak->entries[i].name, want) == 0)
        {
            uint32_t n = pak->entries[i].size;
            char *buf;
            if (n > 64 * 1024 * 1024) return NULL;
            buf = (char *)malloc(n + 1);
            if (!buf) return NULL;
            FILE *src = pak->entries[i].part ? pak->f2 : pak->f;
            if (!src || ob_fseek(src, (long long)pak->entries[i].start, SEEK_SET) ||
                fread(buf, 1, n, src) != n)
            {
                free(buf);
                return NULL;
            }
            buf[n] = 0;
            return buf;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------------ */
/* Folder / pak source abstraction                                          */
/* ------------------------------------------------------------------------ */

static void source_add_file(detect_source *s, const char *rel)
{
    int i;
    for (i = 0; i < s->count; i++)
        if (ci_equal(s->files[i], rel)) return;
    if (s->count >= 200000) return;
    if (s->count == s->cap)
    {
        int nc = s->cap ? s->cap * 2 : 256;
        char **nf = (char **)realloc(s->files, (size_t)nc * sizeof(char *));
        if (!nf) return;
        s->files = nf;
        s->cap = nc;
    }
    s->files[s->count++] = xstrdup(rel);
}

static void source_walk(detect_source *s, const char *rel)
{
    char full[MAX_NAME * 2];
    DIR *d;
    struct dirent *e;

    if (rel[0])
        snprintf(full, sizeof(full), "%s/%s", s->root, rel);
    else
        snprintf(full, sizeof(full), "%s", s->root);
    d = opendir(full);
    if (!d) return;
    while ((e = readdir(d)) != NULL)
    {
        char child[MAX_NAME];
        ob_stat_t st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (!rel[0])
            snprintf(child, sizeof(child), "%s", e->d_name);
        else
            snprintf(child, sizeof(child), "%s/%s", rel, e->d_name);
        snprintf(full, sizeof(full), "%s/%s", s->root, child);
        if (!ob_stat(full, &st)) continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
        {
            if (!ci_equal(e->d_name, ".git"))
                source_walk(s, child);
        }
        else
            source_add_file(s, child);
    }
    closedir(d);
}

static int source_open(detect_source *s, const char *path)
{
    ob_stat_t st;
    memset(s, 0, sizeof(*s));
    if (!ob_stat(path, &st)) return 0;
    if ((st.st_mode & S_IFMT) == S_IFDIR)
    {
        s->folder = 1;
        snprintf(s->root, sizeof(s->root), "%s", path);
        source_walk(s, "");
        return 1;
    }
    return pak_open(&s->pak, path);
}

static void source_close(detect_source *s)
{
    int i;
    if (s->folder)
    {
        for (i = 0; i < s->count; i++) free(s->files[i]);
        free(s->files);
        memset(s, 0, sizeof(*s));
    }
    else
        pak_close(&s->pak);
}

static int source_count(detect_source *s)
{
    return s->folder ? s->count : s->pak.count;
}

static const char *source_name(detect_source *s, int i)
{
    return s->folder ? s->files[i] : s->pak.entries[i].name;
}

static char *source_read(detect_source *s, const char *rel)
{
    if (!s->folder) return pak_read(&s->pak, rel);
    {
        int i;
        char full[MAX_NAME * 2];
        for (i = 0; i < s->count; i++)
        {
            if (ci_equal(s->files[i], rel))
            {
                snprintf(full, sizeof(full), "%s/%s", s->root, s->files[i]);
                return read_disk_file(full, 64 * 1024 * 1024, NULL);
            }
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------------ */
/* Hints: nearby log / exe / build tag in the name                          */
/* ------------------------------------------------------------------------ */

static int find_file_ci(const char *dir, const char *name, char *out, size_t out_size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d) return 0;
    while ((e = readdir(d)) != NULL)
    {
        if (ci_equal(e->d_name, name))
        {
            snprintf(out, out_size, "%s/%s", dir, e->d_name);
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}

static int find_dir_ci(const char *dir, const char *name, char *out, size_t out_size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    ob_stat_t st;
    char full[MAX_NAME * 2];
    if (!d) return 0;
    while ((e = readdir(d)) != NULL)
    {
        if (!ci_equal(e->d_name, name)) continue;
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        if (ob_stat(full, &st) && (st.st_mode & S_IFMT) == S_IFDIR)
        {
            snprintf(out, out_size, "%.*s", (int)out_size - 1, full);
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}

static int parse_build_number(const char *text, size_t size)
{
    size_t i;
    for (i = 0; i + 5 < size; i++)
    {
        if (tolower((unsigned char)text[i]) != 'b' ||
            tolower((unsigned char)text[i + 1]) != 'u' ||
            tolower((unsigned char)text[i + 2]) != 'i' ||
            tolower((unsigned char)text[i + 3]) != 'l' ||
            tolower((unsigned char)text[i + 4]) != 'd')
            continue;
        i += 5;
        while (i < size && (text[i] == ' ' || text[i] == '\t' ||
                            text[i] == ':' || text[i] == '#'))
            i++;
        if (i < size && isdigit((unsigned char)text[i]))
        {
            int v = 0, n = 0;
            while (i < size && isdigit((unsigned char)text[i]) && n < 6)
            {
                v = v * 10 + (text[i] - '0');
                i++; n++;
            }
            if (n >= 3 && v >= 1000) return v;
        }
        if (i) i--;
    }
    /* Windows PE version strings are often UTF-16LE (as in upstream OpenBOR
     * executables); AnyBOR inspects Windows binaries as data too. */
    for (i = 0; i + 10 < size; i += 1)
    {
        static const char tag[5] = { 'b', 'u', 'i', 'l', 'd' };
        int k;
        for (k = 0; k < 5; k++)
            if ((unsigned char)text[i + (size_t)k * 2] != (unsigned char)tag[k] ||
                text[i + (size_t)k * 2 + 1] != 0)
                break;
        if (k != 5)
            continue;
        i += 10;
        while (i + 1 < size && text[i + 1] == 0 &&
               (text[i] == ' ' || text[i] == '\t' ||
                text[i] == ':' || text[i] == '#'))
            i += 2;
        if (i + 1 < size && text[i + 1] == 0 && isdigit((unsigned char)text[i]))
        {
            int v = 0, n = 0;
            while (i + 1 < size && text[i + 1] == 0 &&
                   isdigit((unsigned char)text[i]) && n < 6)
            {
                v = v * 10 + (text[i] - '0');
                i += 2; n++;
            }
            if (n >= 3 && v >= 1000) return v;
        }
        if (i) i--;
    }
    return 0;
}

static int is_known_build(int build)
{
    int i;
    for (i = 0; i < OB_NUM_VOCABS; i++)
        if (ob_vocabs[i].id == build) return 1;
    return 0;
}

static int parse_name_tag(const char *name)
{
    const char *p;
    int best = 0;
    size_t i;

    p = ci_strstr(name, "build");
    while (p)
    {
        const char *q = p + 5;
        while (*q == ' ' || *q == ':' || *q == '#' || *q == '_') q++;
        if (isdigit((unsigned char)*q))
        {
            int v = 0, n = 0;
            while (isdigit((unsigned char)*q) && n < 5)
            {
                v = v * 10 + (*q - '0');
                q++;
                n++;
            }
            /* Any complete 3-5 digit Build tag is a hint (AnyBOR's filename
             * grammar), even when that exact build is not in this core; the
             * recommendation step routes it by range/nearest available build. */
            if (n >= 3 && v >= 1000 && v <= 99999 && !isdigit((unsigned char)*q))
                return v;
        }
        p = ci_strstr(p + 5, "build");
    }

    /* [ob4453], ob4453, _4453, (4453), ... */
    for (i = 0; name[i]; i++)
    {
        if (!isdigit((unsigned char)name[i])) continue;
        if (i > 0 && (isalnum((unsigned char)name[i - 1]) || name[i - 1] == '_') &&
            !(i >= 2 && (name[i - 1] == 'b' || name[i - 1] == 'B') &&
              (name[i - 2] == 'o' || name[i - 2] == 'O')))
            continue;
        {
            int v = atoi(name + i);
            if (is_known_build(v) && !best) best = v;
            while (isdigit((unsigned char)name[i])) i++;
            if (i) i--;
        }
    }
    return best;
}

static int hint_log(const char *path, int is_folder, ob_detect_hints *h)
{
    char dir[MAX_NAME], logs[MAX_NAME], file[MAX_NAME * 2], *text;
    size_t size = 0;

    if (is_folder)
        snprintf(dir, sizeof(dir), "%s", path);
    else
        path_dirname(path, dir, sizeof(dir));

    if (!find_dir_ci(dir, "Logs", logs, sizeof(logs)))
        snprintf(logs, sizeof(logs), "%s", dir);
    if (!find_file_ci(logs, "OpenBorLog.txt", file, sizeof(file)))
        return 0;
    text = read_disk_file(file, 8 * 1024 * 1024, &size);
    if (!text) return 0;
    h->log_build = parse_build_number(text, size);
    if (h->log_build)
        snprintf(h->log_source, sizeof(h->log_source), "%.*s",
                 (int)sizeof(h->log_source) - 1, file);
    free(text);
    return h->log_build != 0;
}

/* Executable candidates follow AnyBOR's binary-name rule: executable
 * extensions plus bare OpenBOR names; archives/documents are not candidates.
 * Adjacent candidates are inspected within bounded limits; conflicting
 * builds are treated as ambiguous and ignored. */
static int exe_candidate_name(const char *name)
{
    size_t n = strlen(name);
    const char *suffix = strrchr(name, '.');
    if (suffix && (ci_equal(suffix, ".exe") || ci_equal(suffix, ".appimage") ||
                   ci_equal(suffix, ".apk") || ci_equal(suffix, ".elf") ||
                   ci_equal(suffix, ".gpe") || ci_equal(suffix, ".dge") ||
                   ci_equal(suffix, ".opk")))
        return ci_strstr(name, "borpak") ? 0 : 1;
    if (ci_equal(name, "boot.dol") || ci_equal(name, "eboot.pbp") ||
        ci_equal(name, "1st_read.bin"))
        return 1;
    return n >= 7 && !strncasecmp(name, "openbor", 7) &&
           (n == 7 || (!suffix && (name[7] == '-' || name[7] == '_')));
}

static int hint_exe(const char *path, int is_folder, ob_detect_hints *h)
{
    char dir[MAX_NAME], stem[256], file[MAX_NAME * 2];
    char first_file[MAX_NAME * 2] = "";
    char **names = NULL;
    int nnames = 0, i;
    int found_build = 0, conflict = 0;
    uint64_t total_bytes = 0;

    if (is_folder)
        snprintf(dir, sizeof(dir), "%s", path);
    else
        path_dirname(path, dir, sizeof(dir));

    if (!is_folder)
    {
        char name[300];
        path_stem(path, stem, sizeof(stem));
        snprintf(name, sizeof(name), "%s.exe", stem);
        if (find_file_ci(dir, name, file, sizeof(file)))
        {
            size_t sz = 0;
            char *text = read_disk_file(file, 64 * 1024 * 1024, &sz);
            if (text)
            {
                found_build = parse_build_number(text, sz);
                free(text);
            }
            if (found_build)
            {
                h->exe_build = found_build;
                snprintf(h->exe_source, sizeof(h->exe_source), "%.*s",
                         (int)sizeof(h->exe_source) - 1, file);
                return 1;
            }
        }
    }

    {
        DIR *d = opendir(dir);
        struct dirent *e;
        if (!d)
            return 0;
        while ((e = readdir(d)) != NULL)
        {
            if (e->d_name[0] == '.')
                continue;
            if (!exe_candidate_name(e->d_name))
                continue;
            {
                char **nn = (char **)realloc(names, (size_t)(nnames + 1) * sizeof(char *));
                if (!nn)
                    break;
                names = nn;
            }
            names[nnames] = xstrdup(e->d_name);
            if (!names[nnames])
                break;
            nnames++;
            if (nnames >= 16)
                break;
        }
        closedir(d);
    }
    if (!nnames)
    {
        free(names);
        return 0;
    }
    for (i = 0; i < nnames; i++)
    {
        int j;
        for (j = i + 1; j < nnames; j++)
            if (strcmp(names[j], names[i]) < 0)
            {
                char *tmp = names[i];
                names[i] = names[j];
                names[j] = tmp;
            }
    }
    for (i = 0; i < nnames; i++)
    {
        ob_stat_t st;
        uint64_t fsize;
        char *text;
        size_t sz = 0;
        int build;
        snprintf(file, sizeof(file), "%s/%s", dir, names[i]);
        if (!ob_stat(file, &st) || (st.st_mode & S_IFMT) == S_IFDIR)
            continue;
        fsize = (uint64_t)st.st_size;
        if (fsize < 1024 || fsize > 64ULL * 1024 * 1024 ||
            total_bytes + fsize > 128ULL * 1024 * 1024)
            continue;
        total_bytes += fsize;
        text = read_disk_file(file, 64 * 1024 * 1024, &sz);
        if (!text)
            continue;
        build = parse_build_number(text, sz);
        free(text);
        if (!build)
            continue;
        if (!found_build)
        {
            found_build = build;
            snprintf(first_file, sizeof(first_file), "%s", file);
        }
        else if (build != found_build)
        {
            conflict = 1;
            break;
        }
    }
    for (i = 0; i < nnames; i++)
        free(names[i]);
    free(names);
    if (conflict || !found_build)
        return 0;
    h->exe_build = found_build;
    snprintf(h->exe_source, sizeof(h->exe_source), "%.*s",
             (int)sizeof(h->exe_source) - 1, first_file);
    return 1;
}

/* Explicit per-game hints: our "<game.pak>.ini" (also used for transforms)
 * with engine=/build=, or an AnyBOR-style sibling "<stem>.anybor" descriptor
 * with an [overrides] engine setting. */
static void hint_override(const char *path, int is_folder, ob_detect_hints *h)
{
    char dir[MAX_NAME], stem[256], ini[MAX_NAME * 2], anybor[MAX_NAME * 2];
    FILE *f;
    char line[512];
    int in_overrides = 0;

    if (is_folder)
        return;
    path_dirname(path, dir, sizeof(dir));
    path_stem(path, stem, sizeof(stem));
    snprintf(ini, sizeof(ini), "%s.ini", path);
    f = fopen(ini, "rb");
    if (f)
    {
        while (fgets(line, sizeof(line), f))
        {
            char *s = line, *eq, *key, *val, *e;
            while (*s == ' ' || *s == '\t') s++;
            if (strncasecmp(s, "engine", 6) && strncasecmp(s, "build", 5))
                continue;
            eq = strchr(s, '=');
            if (!eq) continue;
            *eq = 0;
            key = s;
            val = eq + 1;
            while (*val == ' ' || *val == '\t') val++;
            e = val + strlen(val);
            while (e > val && (e[-1] == '\n' || e[-1] == '\r' ||
                               e[-1] == ' ' || e[-1] == '\t'))
                *--e = 0;
            if ((!strncasecmp(key, "engine", 6) && (key[6] == 0 || key[6] == ' ' || key[6] == '\t')) ||
                (!strncasecmp(key, "build", 5) && (key[5] == 0 || key[5] == ' ' || key[5] == '\t')))
            {
                int b = parse_build_number(val, strlen(val));
                if (!b) b = parse_name_tag(val);
                if (b)
                {
                    h->override_build = b;
                    snprintf(h->override_source, sizeof(h->override_source), "%s", ini);
                    fclose(f);
                    return;
                }
            }
        }
        fclose(f);
    }
    snprintf(anybor, sizeof(anybor), "%s/%s.anybor", dir, stem);
    f = fopen(anybor, "rb");
    if (f)
    {
        while (fgets(line, sizeof(line), f))
        {
            char *s = line, *eq, *val;
            while (*s == ' ' || *s == '\t') s++;
            if (*s == '[')
            {
                in_overrides = !strncasecmp(s, "[overrides]", 11);
                continue;
            }
            if (!in_overrides || strncasecmp(s, "engine", 6))
                continue;
            eq = strchr(s, '=');
            if (!eq) continue;
            val = eq + 1;
            while (*val == ' ' || *val == '\t') val++;
            {
                int b = parse_build_number(val, strlen(val));
                if (!b) b = parse_name_tag(val);
                if (b)
                {
                    h->override_build = b;
                    snprintf(h->override_source, sizeof(h->override_source), "%s", anybor);
                    break;
                }
            }
        }
        fclose(f);
    }
}

static void merge_detect_hints(ob_detect_hints *dst, const ob_detect_hints *src)
{
    if (!dst || !src)
        return;
    if (!dst->override_build && src->override_build)
    {
        dst->override_build = src->override_build;
        snprintf(dst->override_source, sizeof(dst->override_source), "%s",
                 src->override_source);
    }
    if (!dst->log_build && src->log_build)
    {
        dst->log_build = src->log_build;
        snprintf(dst->log_source, sizeof(dst->log_source), "%s", src->log_source);
    }
    if (!dst->exe_build && src->exe_build)
    {
        dst->exe_build = src->exe_build;
        snprintf(dst->exe_source, sizeof(dst->exe_source), "%s", src->exe_source);
    }
    if (!dst->name_tag && src->name_tag)
    {
        dst->name_tag = src->name_tag;
        snprintf(dst->name_source, sizeof(dst->name_source), "%s", src->name_source);
    }
}

void ob_detect_collect_hints(const char *path, const char *hint_path, ob_detect_hints *out)
{
    ob_stat_t st;
    int is_folder;
    const char *hp = hint_path ? hint_path : path;
    char stem[256];

    memset(out, 0, sizeof(*out));
    if (!path || !ob_stat(hp, &st)) return;
    is_folder = (st.st_mode & S_IFMT) == S_IFDIR;

    hint_override(hp, is_folder, out);
    hint_log(hp, is_folder, out);
    hint_exe(hp, is_folder, out);

    if (is_folder && (!hint_path || !strcmp(hp, path)))
        snprintf(stem, sizeof(stem), "%s", path_basename(hp));
    else
        path_stem(hp, stem, sizeof(stem));
    out->name_tag = parse_name_tag(stem);
    if (!out->name_tag)
        out->name_tag = parse_name_tag(path_basename(hp));
    if (out->name_tag)
        snprintf(out->name_source, sizeof(out->name_source), "%s", path_basename(hp));
}

/* ------------------------------------------------------------------------ */
/* Token collection                                                         */
/* ------------------------------------------------------------------------ */

static unsigned token_hash(int cat, const char *tok)
{
    uint64_t h = fnv1a(0, tok, strlen(tok));
    return (unsigned)((h ^ (unsigned)cat * 2654435761u) & 0x7fffffff);
}

static void scan_init(scan_t *s)
{
    memset(s, 0, sizeof(*s));
    s->nbuckets = 8192;
    s->buckets = (int *)calloc((size_t)s->nbuckets, sizeof(int));
}

static void add_token(scan_t *s, int cat, const char *tok)
{
    char low[160];
    unsigned h;
    int idx;
    size_t i;

    if (!tok || !tok[0] || strlen(tok) >= sizeof(low)) return;
    for (i = 0; tok[i] && i < sizeof(low) - 1; i++)
        low[i] = (char)(cat == CAT_CONST ? toupper((unsigned char)tok[i])
                                         : tolower((unsigned char)tok[i]));
    low[i] = 0;
    if (!low[0]) return;

    h = token_hash(cat, low) & (unsigned)(s->nbuckets - 1);
    for (idx = s->buckets ? s->buckets[h] : 0; idx; idx = s->next[idx - 1])
    {
        token_t *t = &s->tokens[idx - 1];
        if (t->cat == cat && !strcmp(t->tok, low))
        {
            t->count++;
            return;
        }
    }
    if (s->count >= MAX_TOKENS) return;
    if (s->count == s->cap)
    {
        int nc = s->cap ? s->cap * 2 : 512;
        token_t *nt = (token_t *)realloc(s->tokens, (size_t)nc * sizeof(token_t));
        int *nn;
        if (!nt) return;
        s->tokens = nt;
        nn = (int *)realloc(s->next, (size_t)nc * sizeof(int));
        if (!nn) return;
        s->next = nn;
        s->cap = nc;
    }
    s->next[s->count] = s->buckets ? s->buckets[h] : 0;
    if (s->buckets) s->buckets[h] = s->count + 1;
    s->tokens[s->count].cat = (unsigned char)cat;
    s->tokens[s->count].tok = xstrdup(low);
    s->tokens[s->count].file = xstrdup(s->curfile[0] ? s->curfile : "(unknown)");
    s->tokens[s->count].line = s->curline;
    s->tokens[s->count].count = 1;
    s->count++;
}

static void queue_file(scan_t *s, const char *path, int cat)
{
    int i;
    char p[MAX_NAME];

    snprintf(p, sizeof(p), "%s", path);
    normalize_path(p);
    for (i = 0; i < s->nfiles; i++)
        if (!strcmp(s->files[i], p)) return;
    if (s->nfiles >= MAX_FILES) return;
    if (s->nfiles == s->fcap)
    {
        int nc = s->fcap ? s->fcap * 2 : 256;
        char **nf = (char **)realloc(s->files, (size_t)nc * sizeof(char *));
        unsigned char *nc2;
        if (!nf) return;
        s->files = nf;
        nc2 = (unsigned char *)realloc(s->fcat, (size_t)nc);
        if (!nc2) return;
        s->fcat = nc2;
        s->fcap = nc;
    }
    s->files[s->nfiles] = xstrdup(p);
    s->fcat[s->nfiles] = (unsigned char)cat;
    s->nfiles++;
}

static void add_userfunc(scan_t *s, const char *name)
{
    int i;
    for (i = 0; i < s->nuser; i++)
        if (!strcasecmp(s->userfuncs[i], name)) return;
    if (s->nuser == s->ucap)
    {
        int nc = s->ucap ? s->ucap * 2 : 128;
        char **n = (char **)realloc(s->userfuncs, (size_t)nc * sizeof(char *));
        if (!n) return;
        s->userfuncs = n;
        s->ucap = nc;
    }
    s->userfuncs[s->nuser++] = xstrdup(name);
}

/* Splits one text line into up to `max` whitespace separated words
 * (OpenBOR txt syntax: '#' starts a comment). */
static int split_words(char *line, char **w, int max)
{
    int n = 0;
    char *p = line, *hash = strchr(line, '#');
    if (hash) *hash = 0;
    while (*p && n < max)
    {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        w[n++] = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (*p) *p++ = 0;
    }
    return n;
}

static void scan_script(scan_t *s, const char *src, int base_line);

/* Scans an OpenBOR text file (models.txt, levels.txt, model or level file). */
static void scan_txt(scan_t *s, char *buf, int cat)
{
    char *line = buf, *next;
    int lineno = 1;
    char *script_start = NULL;

    while (line && *line)
    {
        char copy[4096];
        char *w[4];
        int n;

        next = strpbrk(line, "\r\n");
        if (next)
        {
            *next++ = 0;
            while (*next == '\r' || *next == '\n') next++;
        }
        s->curline = lineno++;

        if (script_start)
        {
            char *end = (char *)ci_strstr(line, "@end_script");
            if (end)
            {
                *end = 0;
                scan_script(s, line, s->curline);
                script_start = NULL;
            }
            else
                scan_script(s, line, s->curline);
            line = next;
            continue;
        }
        {
            char *start = (char *)ci_strstr(line, "@script");
            if (start)
            {
                char *after = start + 7;
                char *end = (char *)ci_strstr(after, "@end_script");
                s->inline_script = 1;
                if (end)
                {
                    *end = 0;
                    scan_script(s, after, s->curline);
                }
                else
                {
                    scan_script(s, after, s->curline);
                    script_start = after;
                }
                line = next;
                continue;
            }
        }
        {
            char *start = (char *)ci_strstr(line, "@cmd");
            if (start)
            {
                char *after = start + 4;
                char fn[128];
                int k = 0;
                while (*after && isspace((unsigned char)*after)) after++;
                while (after[k] && !isspace((unsigned char)after[k]) &&
                       after[k] != '(' && k < (int)sizeof(fn) - 1)
                {
                    fn[k] = after[k];
                    k++;
                }
                fn[k] = 0;
                if (fn[0])
                    add_token(s, CAT_BUILTIN, fn);
                scan_script(s, after, s->curline);
                line = next;
                continue;
            }
        }

        snprintf(copy, sizeof(copy), "%s", line);
        n = split_words(copy, w, 4);
        if (n > 0)
        {
            add_token(s, cat, w[0]);

            if (cat == CAT_MODELSTXT && n >= 3 &&
                (!strcasecmp(w[0], "load") || !strcasecmp(w[0], "know")))
                queue_file(s, w[2], CAT_MODEL);
            else if (cat == CAT_LEVELORDER && n >= 2 && !strcasecmp(w[0], "file"))
                queue_file(s, w[1], CAT_LEVEL);
            else if (n >= 2 && strlen(w[0]) > 6 &&
                     !strcasecmp(w[0] + strlen(w[0]) - 6, "script"))
                queue_file(s, w[1], CAT_BUILTIN); /* animationscript, onspawnscript, ... */
        }
        line = next;
    }
}

static int is_c_keyword(const char *w)
{
    static const char *const kw[] = {
        "if", "else", "while", "for", "do", "switch", "case", "return", "break",
        "continue", "sizeof", "void", "int", "float", "char", "long", "double",
        "short", "signed", "unsigned", "static", "const", "struct", "default",
        "goto", "import", "include", "define", "elseif", NULL
    };
    int i;
    for (i = 0; kw[i]; i++)
        if (!strcmp(w, kw[i])) return 1;
    return 0;
}

static int is_property_function(const char *f)
{
    char low[64];
    size_t i;
    if (strlen(f) >= sizeof(low)) return 0;
    for (i = 0; f[i]; i++) low[i] = (char)tolower((unsigned char)f[i]);
    low[i] = 0;
    return strstr(low, "property") || strstr(low, "variant");
}

/* Collects builtin calls, openborconstant() names, property names quoted as
 * arguments of property/variant functions, and the names of functions the
 * script defines itself. */
static void scan_script(scan_t *s, const char *src, int base_line)
{
    const char *p = src;
    char word[128], prev[128] = "";
    char calls[32][128];
    int depth = 0;
    int lineno = base_line;

    while (*p)
    {
        if (*p == '\n')
        {
            lineno++;
            p++;
            continue;
        }
        if (p[0] == '/' && p[1] == '/')
        {
            while (*p && *p != '\n') p++;
            continue;
        }
        if (p[0] == '/' && p[1] == '*')
        {
            const char *e = strstr(p + 2, "*/");
            if (e)
            {
                const char *q;
                for (q = p; q < e; q++)
                    if (*q == '\n') lineno++;
                p = e + 2;
            }
            else
            {
                while (*p)
                {
                    if (*p == '\n') lineno++;
                    p++;
                }
            }
            continue;
        }
        if (*p == '"')
        {
            int n = 0;
            p++;
            while (*p && *p != '"' && *p != '\n')
            {
                if (*p == '\\' && p[1]) p++;
                if (n < (int)sizeof(word) - 1) word[n++] = *p;
                p++;
            }
            word[n] = 0;
            if (*p == '"') p++;
            if (depth > 0 && depth <= 32)
            {
                const char *fn = calls[depth - 1];
                s->curline = lineno;
                if (!strcasecmp(fn, "openborconstant"))
                    add_token(s, CAT_CONST, word);
                else if (n > 0 && n < 48 && is_property_function(fn))
                    add_token(s, CAT_PROP, word);
            }
            prev[0] = 0;
            continue;
        }
        if (isalpha((unsigned char)*p) || *p == '_')
        {
            int n = 0;
            const char *q;
            while ((isalnum((unsigned char)*p) || *p == '_') &&
                   n < (int)sizeof(word) - 1)
                word[n++] = *p++;
            word[n] = 0;
            for (q = p; *q == ' ' || *q == '\t'; q++) ;
            if (*q == '(' && !is_c_keyword(word))
            {
                if (!strcmp(prev, "void") || !strcmp(prev, "int") ||
                    !strcmp(prev, "float") || !strcmp(prev, "char") ||
                    !strcmp(prev, "long") || !strcmp(prev, "double"))
                    add_userfunc(s, word);
                else if (!strncmp(word, "fab_", 4) || !strncmp(word, "sab_", 4))
                    s->fab_calls++;
                else
                {
                    s->curline = lineno;
                    add_token(s, CAT_BUILTIN, word);
                }
                if (depth < 32) snprintf(calls[depth], sizeof(calls[depth]), "%s", word);
                depth++;
                p = q + 1;
                prev[0] = 0;
                continue;
            }
            snprintf(prev, sizeof(prev), "%s", word);
            continue;
        }
        if (*p == '(')
        {
            if (depth < 32) calls[depth][0] = 0;
            depth++;
        }
        else if (*p == ')')
        {
            if (depth > 0) depth--;
        }
        else if (*p == ';' || *p == '{' || *p == '}')
            depth = 0;
        if (!isspace((unsigned char)*p))
            prev[0] = 0;
        p++;
    }
}

static void scan_free(scan_t *s)
{
    int i;
    for (i = 0; i < s->count; i++)
    {
        free(s->tokens[i].tok);
        free(s->tokens[i].file);
    }
    for (i = 0; i < s->nfiles; i++) free(s->files[i]);
    for (i = 0; i < s->nuser; i++) free(s->userfuncs[i]);
    free(s->tokens);
    free(s->files);
    free(s->fcat);
    free(s->userfuncs);
    free(s->buckets);
    free(s->next);
    memset(s, 0, sizeof(*s));
}

/* ------------------------------------------------------------------------ */
/* Classification and full source scan                                      */
/* ------------------------------------------------------------------------ */

static int starts_with_ci(const char *s, const char *prefix)
{
    size_t n = strlen(prefix);
    size_t i;
    for (i = 0; i < n; i++)
        if (!s[i] || tolower((unsigned char)s[i]) != tolower((unsigned char)prefix[i]))
            return 0;
    return 1;
}

static int classify_path(const char *p)
{
    if (ci_ends_with(p, ".c") || ci_ends_with(p, ".h"))
        return CAT_BUILTIN;
    if (!ci_ends_with(p, ".txt"))
        return -1;

    if (ci_equal(p, "data/models.txt")) return CAT_MODELSTXT;
    if (ci_equal(p, "data/levels.txt")) return CAT_LEVELORDER;
    if (starts_with_ci(p, "data/levels/") || starts_with_ci(p, "data/scenes/"))
        return CAT_LEVEL;
    if (ci_equal(p, "data/menu.txt") || ci_equal(p, "data/lifebar.txt") ||
        starts_with_ci(p, "data/menu") || starts_with_ci(p, "data/video"))
        return CAT_MENU;
    if (starts_with_ci(p, "data/chars/") || starts_with_ci(p, "data/models/") ||
        starts_with_ci(p, "data/bgs/") || starts_with_ci(p, "data/items/") ||
        starts_with_ci(p, "data/enemies/") || starts_with_ci(p, "data/obstacles/") ||
        starts_with_ci(p, "data/misc/") || starts_with_ci(p, "data/weapons/") ||
        starts_with_ci(p, "data/props/") || starts_with_ci(p, "data/entities/"))
        return CAT_MODEL;
    return -1;
}

static void scan_source(detect_source *src, scan_t *s)
{
    int i, n = source_count(src);

    queue_file(s, "data/models.txt", CAT_MODELSTXT);
    queue_file(s, "data/levels.txt", CAT_LEVELORDER);
    queue_file(s, "data/menu.txt", CAT_MENU);
    queue_file(s, "data/video.txt", CAT_MENU);

    for (i = 0; i < n; i++)
    {
        int cat = classify_path(source_name(src, i));
        if (ci_ends_with(source_name(src, i), ".webm"))
            s->webm_files++;
        if (cat >= 0)
            queue_file(s, source_name(src, i), cat);
    }

    for (i = 0; i < s->nfiles; i++)
    {
        char *buf;
        snprintf(s->curfile, sizeof(s->curfile), "%s", s->files[i]);
        s->curline = 1;
        buf = source_read(src, s->files[i]);
        if (!buf) continue;
        if (s->fcat[i] == CAT_BUILTIN)
        {
            scan_script(s, buf, 1);
            s->script_files++;
        }
        else
        {
            scan_txt(s, buf, s->fcat[i]);
            s->text_files++;
        }
        free(buf);
    }
}

/* ------------------------------------------------------------------------ */
/* Parsed-text cache (per pak/folder identity hash)                         */
/* ------------------------------------------------------------------------ */

#define DETECT_CACHE_SIZE 32
static struct
{
    uint64_t key;
    scan_t scan;
    int used;
} g_cache[DETECT_CACHE_SIZE];
static int g_cache_count;

static int cache_slot(uint64_t key)
{
    int i;
    for (i = 0; i < g_cache_count; i++)
        if (g_cache[i].used && g_cache[i].key == key) return i;
    return -1;
}

static int cache_store(uint64_t key, scan_t *s)
{
    int i;
    if (g_cache_count < DETECT_CACHE_SIZE)
        i = g_cache_count++;
    else
    {
        i = 0;
        while (i < DETECT_CACHE_SIZE && g_cache[i].used) i++;
        if (i >= DETECT_CACHE_SIZE) return 0;
    }
    g_cache[i].key = key;
    g_cache[i].scan = *s;
    g_cache[i].used = 1;
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Vocabulary hash sets                                                     */
/* ------------------------------------------------------------------------ */

typedef struct
{
    const char **slots;
    unsigned mask;
    const char **prefix;
    int nprefix, pcap;
} ob_vocab_set;

static ob_vocab_set g_sets[OB_NUM_VOCABS][CAT_COUNT];
static int g_sets_built[OB_NUM_VOCABS];

static const char *const *vocab_list(const ob_vocab *v, int cat)
{
    switch (cat)
    {
    case CAT_MODELSTXT:  return v->modelstxt;
    case CAT_MODEL:      return v->model;
    case CAT_LEVEL:      return v->level;
    case CAT_LEVELORDER: return v->levelorder;
    case CAT_MENU:       return v->menu;
    case CAT_BUILTIN:    return v->builtin;
    case CAT_CONST:      return v->constant;
    default:             return v->property;
    }
}

static int find_vocab_index(int id)
{
    int i;
    for (i = 0; i < OB_NUM_VOCABS; i++)
        if (ob_vocabs[i].id == id) return i;
    return -1;
}

static void set_build(ob_vocab_set *set, const char *const *list)
{
    int n = 0, size = 1, i;

    memset(set, 0, sizeof(*set));
    for (i = 0; list[i]; i++)
        if (list[i][strlen(list[i]) - 1] != '#') n++;
    while (size < n * 2 + 1) size <<= 1;
    set->slots = (const char **)calloc((size_t)size, sizeof(char *));
    set->mask = (unsigned)size - 1;
    if (!set->slots) return;

    for (i = 0; list[i]; i++)
    {
        size_t len = strlen(list[i]);
        if (len && list[i][len - 1] == '#')
        {
            if (set->nprefix == set->pcap)
            {
                int nc = set->pcap ? set->pcap * 2 : 16;
                const char **np = (const char **)realloc(set->prefix, (size_t)nc * sizeof(char *));
                if (!np) continue;
                set->prefix = np;
                set->pcap = nc;
            }
            set->prefix[set->nprefix++] = list[i];
        }
        else
        {
            unsigned h = (unsigned)(fnv1a(0, list[i], len) & set->mask);
            while (set->slots[h]) h = (h + 1) & set->mask;
            set->slots[h] = list[i];
        }
    }
}

static void ensure_sets(int vi)
{
    int c;
    if (g_sets_built[vi]) return;
    for (c = 0; c < CAT_COUNT; c++)
        set_build(&g_sets[vi][c], vocab_list(&ob_vocabs[vi], c));
    g_sets_built[vi] = 1;
}

static int vocab_has_idx(int vi, int cat, const char *tok)
{
    ob_vocab_set *set;
    unsigned h;
    int i;

    if (vi < 0 || vi >= OB_NUM_VOCABS) return 1;
    ensure_sets(vi);
    set = &g_sets[vi][cat];
    if (!set->slots) return 1;
    h = (unsigned)(fnv1a(0, tok, strlen(tok)) & set->mask);
    while (set->slots[h])
    {
        if (!strcmp(set->slots[h], tok)) return 1;
        h = (h + 1) & set->mask;
    }
    for (i = 0; i < set->nprefix; i++)
    {
        const char *e = set->prefix[i];
        size_t n = strlen(e) - 1;
        const char *d;
        if (strncmp(tok, e, n)) continue;
        d = tok + n;
        if (!*d) continue;
        while (*d && isdigit((unsigned char)*d)) d++;
        if (!*d) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Matching / scoring                                                       */
/* ------------------------------------------------------------------------ */

static int is_userfunc(const scan_t *s, const char *tok)
{
    int i;
    for (i = 0; i < s->nuser; i++)
        if (!strcasecmp(s->userfuncs[i], tok)) return 1;
    return 0;
}

static int token_known(int vi, const scan_t *s, int cat, const char *name)
{
    int i;
    for (i = 0; i < s->count; i++)
        if (s->tokens[i].cat == cat && !strcasecmp(s->tokens[i].tok, name))
            return vocab_has_idx(vi, cat, s->tokens[i].tok);
    return 0;
}

static void add_feature(ob_engine_analysis *a, const char *tag)
{
    int i;
    for (i = 0; i < a->feature_count; i++)
        if (!strcmp(a->features[i], tag)) return;
    if (a->feature_count >= OB_DETECT_MAX_FEATURES) return;
    snprintf(a->features[a->feature_count++], OB_DETECT_FEATURE_LEN, "%s", tag);
}

static void fill_features(ob_engine_analysis *a, int vi, const scan_t *s,
                          int webm_files, int fab_calls)
{
    int i, any;

    for (i = 0; i < s->count; i++)
    {
        if (s->tokens[i].cat == CAT_BUILTIN && !is_userfunc(s, s->tokens[i].tok))
        {
            if (vocab_has_idx(vi, CAT_BUILTIN, s->tokens[i].tok))
            {
                add_feature(a, "scripts");
                break;
            }
        }
    }
    if (token_known(vi, s, CAT_MODEL, "animationscript")) add_feature(a, "animation_scripts");
    if (token_known(vi, s, CAT_MODEL, "attack")) add_feature(a, "attack_boxes");
    if (token_known(vi, s, CAT_MODEL, "freespecial")) add_feature(a, "freespecials");
    if (token_known(vi, s, CAT_MODEL, "followanim")) add_feature(a, "followups");
    if (token_known(vi, s, CAT_LEVEL, "spawn")) add_feature(a, "spawn");
    if (token_known(vi, s, CAT_LEVEL, "group")) add_feature(a, "groups");
    if (token_known(vi, s, CAT_LEVEL, "at")) add_feature(a, "at");
    if (token_known(vi, s, CAT_LEVEL, "background")) add_feature(a, "backgrounds");
    if (token_known(vi, s, CAT_LEVEL, "scroll")) add_feature(a, "scroll");
    if (token_known(vi, s, CAT_LEVEL, "palette")) add_feature(a, "palette");
    if (token_known(vi, s, CAT_MODELSTXT, "music") ||
        token_known(vi, s, CAT_MODEL, "music") ||
        token_known(vi, s, CAT_LEVEL, "music"))
        add_feature(a, "music");

    any = 0;
    for (i = 0; i < s->count; i++)
        if (s->tokens[i].cat == CAT_LEVELORDER &&
            vocab_has_idx(vi, CAT_LEVELORDER, s->tokens[i].tok))
            any = 1;
    if (any) add_feature(a, "level_order");

    any = 0;
    for (i = 0; i < s->count; i++)
        if (s->tokens[i].cat == CAT_MENU &&
            vocab_has_idx(vi, CAT_MENU, s->tokens[i].tok))
            any = 1;
    if (any) add_feature(a, "menu_config");

    any = 0;
    for (i = 0; i < s->count; i++)
        if (s->tokens[i].cat == CAT_CONST && vocab_has_idx(vi, CAT_CONST, s->tokens[i].tok))
            any = 1;
    if (any) add_feature(a, "constants");

    any = 0;
    for (i = 0; i < s->count; i++)
        if (s->tokens[i].cat == CAT_PROP && vocab_has_idx(vi, CAT_PROP, s->tokens[i].tok))
            any = 1;
    if (any) add_feature(a, "properties");

    if (webm_files) add_feature(a, "webm_video");
    if (fab_calls) add_feature(a, "fab_scripts");
}

/* ------------------------------------------------------------------------ */
/* Recommendation                                                           */
/* ------------------------------------------------------------------------ */

static int analysis_acceptable(const ob_engine_analysis *a)
{
    return a->fatal_risk == 0 && a->unknown_count <= HINT_UNKNOWN_TOLERANCE;
}

static int prefer_webm_name(const char *name)
{
    return name && ci_strstr(name, "webm") != NULL;
}

static int catalog_has(const int *ids, int count, int build)
{
    int i;
    for (i = 0; i < count; i++)
        if (ids[i] == build) return 1;
    return 0;
}

/* Pick the available catalogue engine nearest to a routed anchor: the exact
 * build when present, else the first available newer build, else the nearest
 * older one. ids are oldest first. */
static int catalog_near(const int *ids, int count, int anchor)
{
    int i;
    if (catalog_has(ids, count, anchor)) return anchor;
    for (i = 0; i < count; i++)
        if (ids[i] > anchor) return ids[i];
    for (i = count - 1; i >= 0; i--)
        if (ids[i] < anchor) return ids[i];
    return count ? ids[count - 1] : 0;
}

/* AnyBOR-inspired routing for declared build hints (complete Build tags from a
 * log, executable or file name). It applies the engine aliases from
 * tools/engines_extra.txt and the AnyBOR compatibility ranges that differ from
 * "nearest newer available build":
 *
 *   6390              -> alias of 6391
 *   6391..6412        -> 6391 (profile 6391 covers through 6412; the 6392/6412
 *                        test profiles are not bundled here)
 *   7531..7533        -> 7530 (7533/6390-style alias; 7531..7533 use 7555 only
 *                        when no 7530 engine is available)
 *   7556              -> 7555 (the separate 7556 profile is not bundled)
 *   4699/4701         -> 4696; 6203 -> 6212; 6240/6245 -> 6238
 *   newer than newest -> newest available engine (AnyBOR-style newest anchor
 *                        fallback for builds above the bundled history)
 *
 * Returns the engine build to try, or 0 when the normal exact/nearest rules
 * should be used unchanged. */
int ob_detect_route_build(int build, const int *ids, int count)
{
    int alias = 0, anchor = 0, newest;

    if (build <= 0 || !ids || count <= 0) return 0;
    newest = ids[count - 1];

    switch (build)
    {
    case 4699:
    case 4701: alias = 4696; break;
    case 6203: alias = 6212; break;
    case 6240:
    case 6245: alias = 6238; break;
    case 6390: alias = 6391; break;
    case 7533: alias = 7530; break;
    default: break;
    }
    if (alias)
    {
        if (!catalog_has(ids, count, alias)) return 0;
        anchor = alias;
    }
    else if (build >= 6391 && build <= 6412 && build != 6391)
        anchor = 6391;
    else if (build >= 7531 && build <= 7533)
        anchor = 7530;
    else if (build == 7556)
        anchor = 7555;
    else if (build > newest)
        anchor = newest;
    else
        return 0;

    if (anchor <= 0) return 0;
    {
        int picked = catalog_near(ids, count, anchor);
        return picked && picked != build ? picked : 0;
    }
}

static void choose_variant(ob_detect_report *rep, int want_webm)
{
    int i, first = -1;
    int build = rep->recommended_build;
    for (i = 0; i < rep->engine_count; i++)
    {
        if (rep->engines[i].build != build) continue;
        if (first < 0) first = i;
        if (prefer_webm_name(rep->engines[i].name) == want_webm)
        {
            rep->recommended_index = i;
            snprintf(rep->recommended_name, sizeof(rep->recommended_name), "%s",
                     rep->engines[i].name);
            return;
        }
    }
    if (first >= 0)
    {
        rep->recommended_index = first;
        snprintf(rep->recommended_name, sizeof(rep->recommended_name), "%s",
                 rep->engines[first].name);
    }
}

static void recommend(ob_detect_report *rep, const int *ids, int count, int legacy)
{
    int hint = 0, hint_kind = 0;
    int v, best = -1, ties = 0;
    char hint_where[128] = "";

    if (!legacy)
    {
        if (rep->hints.override_build)
        {
            hint = rep->hints.override_build;
            hint_kind = 4;
            snprintf(hint_where, sizeof(hint_where), "%s",
                     rep->hints.override_source[0] ? rep->hints.override_source
                                                   : "the per-game override");
        }
        else if (rep->hints.log_build)
        {
            hint = rep->hints.log_build;
            hint_kind = 1;
            snprintf(hint_where, sizeof(hint_where), "OpenBorLog.txt");
        }
        else if (rep->hints.exe_build)
        {
            hint = rep->hints.exe_build;
            hint_kind = 2;
            snprintf(hint_where, sizeof(hint_where), "the nearby OpenBOR exe");
        }
        else if (rep->hints.name_tag)
        {
            hint = rep->hints.name_tag;
            hint_kind = 3;
            snprintf(hint_where, sizeof(hint_where), "the file/folder name");
        }
    }

    /* FAB extension functions only exist in build 8025. */
    if (rep->fab_calls > 0)
    {
        for (v = 0; v < rep->engine_count; v++)
            if (rep->engines[v].build == 8025)
            {
                rep->recommended_build = 8025;
                rep->recommended_index = v;
                choose_variant(rep, 1);
                rep->confidence = 98;
                snprintf(rep->reason, sizeof(rep->reason),
                         "the scripts call %d FAB extension functions (fab_*/sab_*), only build 8025 supports them",
                         rep->fab_calls);
                return;
            }
    }

    if (hint)
    {
        int closer = -1;
        for (v = 0; v < rep->engine_count; v++)
        {
            if (rep->engines[v].build != hint) continue;
            if (!analysis_acceptable(&rep->engines[v])) continue;
            rep->recommended_build = rep->engines[v].build;
            rep->recommended_index = v;
            choose_variant(rep, rep->webm_files > 0);
            rep->confidence = 95;
            snprintf(rep->reason, sizeof(rep->reason),
                     "matches %s build %d (%d unknown, %d fatal-risk)",
                     hint_where, hint, rep->engines[v].unknown_count,
                     rep->engines[v].fatal_risk);
            if (hint_kind == 3)
                rep->confidence = 90;
            else if (hint_kind == 4)
                rep->confidence = 97;
            return;
        }

        /* The exact build may not be in this core (main build vs full build).
         * AnyBOR-style ranges and engine aliases first: 6391..6412 -> 6391,
         * 7531..7533 -> 7530, 7556 -> 7555, aliases, and builds newer than the
         * newest engine -> newest available engine (best effort). */
        if (!legacy)
        {
            int routed = ob_detect_route_build(hint, ids, count);
            if (routed)
            {
                for (v = 0; v < rep->engine_count; v++)
                {
                    if (rep->engines[v].build != routed) continue;
                    if (!analysis_acceptable(&rep->engines[v])) continue;
                    rep->recommended_build = rep->engines[v].build;
                    rep->recommended_index = v;
                    choose_variant(rep, rep->webm_files > 0);
                    rep->confidence = 91;
                    if (hint > ids[count - 1])
                        snprintf(rep->reason, sizeof(rep->reason),
                                 "matches %s build %d newer than the newest engine; "
                                 "newest-engine fallback %d (%d unknown, %d fatal-risk)",
                                 hint_where, hint, rep->engines[v].build,
                                 rep->engines[v].unknown_count,
                                 rep->engines[v].fatal_risk);
                    else if (hint >= 6391 && hint <= 6412)
                        snprintf(rep->reason, sizeof(rep->reason),
                                 "matches %s build %d in the 6391-6412 range -> %d "
                                 "(%d unknown, %d fatal-risk)",
                                 hint_where, hint, rep->engines[v].build,
                                 rep->engines[v].unknown_count,
                                 rep->engines[v].fatal_risk);
                    else if (hint >= 7531 && hint <= 7533)
                        snprintf(rep->reason, sizeof(rep->reason),
                                 "matches %s build %d in the 7531-7533 range (7533 "
                                 "shares 7530 sources) -> %d (%d unknown, %d fatal-risk)",
                                 hint_where, hint, rep->engines[v].build,
                                 rep->engines[v].unknown_count,
                                 rep->engines[v].fatal_risk);
                    else if (hint == 7556)
                        snprintf(rep->reason, sizeof(rep->reason),
                                 "matches %s build 7556 (separate 7556 profile not bundled) "
                                 "-> nearest compatible 7555 (%d unknown, %d fatal-risk)",
                                 hint_where, rep->engines[v].unknown_count,
                                 rep->engines[v].fatal_risk);
                    else
                        snprintf(rep->reason, sizeof(rep->reason),
                                 "matches %s build %d (engine alias) -> %d "
                                 "(%d unknown, %d fatal-risk)",
                                 hint_where, hint, rep->engines[v].build,
                                 rep->engines[v].unknown_count,
                                 rep->engines[v].fatal_risk);
                    if (hint_kind == 3) rep->confidence = 88;
                    else if (hint_kind == 4) rep->confidence = 95;
                    return;
                }
            }
        }

        /* Use the nearest NEWER available engine that still accepts the mod,
         * then the nearest older one. This keeps a 4453/4432 mod away from
         * 3711 when the core only has the main engines. */
        for (v = 0; v < rep->engine_count; v++)
        {
            if (rep->engines[v].build < hint) continue;
            if (!analysis_acceptable(&rep->engines[v])) continue;
            if (closer < 0 || rep->engines[v].build < rep->engines[closer].build)
                closer = v;
        }
        if (closer < 0)
            for (v = 0; v < rep->engine_count; v++)
            {
                if (rep->engines[v].build >= hint) continue;
                if (!analysis_acceptable(&rep->engines[v])) continue;
                if (closer < 0 || rep->engines[v].build > rep->engines[closer].build)
                    closer = v;
            }
        if (closer >= 0)
        {
            rep->recommended_build = rep->engines[closer].build;
            rep->recommended_index = closer;
            choose_variant(rep, rep->webm_files > 0);
            rep->confidence = 88;
            snprintf(rep->reason, sizeof(rep->reason),
                     "%s build %d is not in this core; closest available engine "
                     "is %d (%d unknown, %d fatal-risk)",
                     hint_where, hint, rep->engines[closer].build,
                     rep->engines[closer].unknown_count,
                     rep->engines[closer].fatal_risk);
            return;
        }
    }

    for (v = 0; v < rep->engine_count; v++)
    {
        if (best < 0) { best = v; continue; }
        if (rep->engines[v].fatal_risk != rep->engines[best].fatal_risk)
        {
            if (rep->engines[v].fatal_risk < rep->engines[best].fatal_risk) best = v;
            continue;
        }
        if (rep->engines[v].unknown_count != rep->engines[best].unknown_count)
        {
            if (rep->engines[v].unknown_count < rep->engines[best].unknown_count) best = v;
            continue;
        }
        if (legacy)
        {
            if (rep->engines[v].build < rep->engines[best].build) best = v;
        }
        else
        {
            if (rep->engines[v].build > rep->engines[best].build) best = v;
        }
    }

    if (best < 0)
    {
        rep->recommended_build = count ? ids[count - 1] : -1;
        rep->confidence = 0;
        snprintf(rep->reason, sizeof(rep->reason), "no engine vocabulary matched");
        return;
    }

    rep->recommended_build = rep->engines[best].build;
    rep->recommended_index = best;
    choose_variant(rep, rep->webm_files > 0);

    for (v = 0; v < rep->engine_count; v++)
        if (rep->engines[v].fatal_risk == rep->engines[best].fatal_risk &&
            rep->engines[v].unknown_count == rep->engines[best].unknown_count &&
            rep->engines[v].build != rep->engines[best].build)
            ties++;

    {
        int tie_penalty = ties * 4;
        if (tie_penalty > 25) tie_penalty = 25;
        rep->confidence = 90 - rep->engines[best].unknown_count * 2 -
                          rep->engines[best].fatal_risk * 8 - tie_penalty;
    }
    if (rep->confidence > 95) rep->confidence = 95;
    if (rep->confidence < 35) rep->confidence = 35;

    if (rep->engines[best].unknown_count == 0 && rep->engines[best].fatal_risk == 0)
        snprintf(rep->reason, sizeof(rep->reason),
                 "understands every command, property and script function%s",
                 legacy ? "; oldest engine on a tie" : "; newest engine on a tie");
    else
        snprintf(rep->reason, sizeof(rep->reason),
                 "fewest fatal-risk unknowns (%d) and unknown items (%d)%s",
                 rep->engines[best].fatal_risk, rep->engines[best].unknown_count,
                 ties ? " (tie broken by engine age)" : "");
    if (hint && hint_kind)
    {
        size_t l = strlen(rep->reason);
        snprintf(rep->reason + l, sizeof(rep->reason) - l,
                 "; hint build %d from %s was not acceptable", hint, hint_where);
    }
}

/* ------------------------------------------------------------------------ */
/* Public analysis                                                          */
/* ------------------------------------------------------------------------ */

static int g_legacy;

void ob_detect_set_legacy(int legacy)
{
    g_legacy = legacy;
}

int ob_detect_get_legacy(void)
{
    return g_legacy;
}

static uint64_t source_key(const char *path)
{
    ob_stat_t st;
    uint64_t h = fnv1a(0, path, strlen(path));
    if (!ob_stat(path, &st)) return 0;
    /* A folder's mtime does not change when files inside it (or in its
     * subfolders) are edited, so folders are never cached. */
    if ((st.st_mode & S_IFMT) == S_IFDIR) return 0;
    h = fnv1a(h, &st.st_size, sizeof(st.st_size));
    h = fnv1a(h, &st.st_mtime, sizeof(st.st_mtime));
    {
        FILE *f = fopen(path, "rb");
        if (f)
        {
            unsigned char head[65536];
            size_t got = fread(head, 1, sizeof(head), f);
            if (got) h = fnv1a(h, head, got);
            fclose(f);
        }
    }
    return h;
}

int ob_detect_analyze_hints(const char *path, const char *hint_path,
                            const char *extra_hint_path,
                            const int *ids, const char *const *names, int count,
                            ob_detect_report *out)
{
    detect_source src;
    scan_t local, *s = &local;
    int i, v, cached = 0;
    int *known_any = NULL;
    uint64_t key = 0;

    memset(out, 0, sizeof(*out));
    snprintf(out->source, sizeof(out->source), "%s", path ? path : "");
    out->recommended_build = count > 0 ? ids[count - 1] : -1;
    {
        ob_stat_t st0;
        if (path && ob_stat(path, &st0))
            out->is_folder = (st0.st_mode & S_IFMT) == S_IFDIR;
    }
    if (count > OB_DETECT_MAX_ENGINES) count = OB_DETECT_MAX_ENGINES;
    out->engine_count = count;
    for (v = 0; v < count; v++)
    {
        out->engines[v].build = ids[v];
        snprintf(out->engines[v].name, sizeof(out->engines[v].name), "%s",
                 names && names[v] ? names[v] : "");
        if (!out->engines[v].name[0])
            snprintf(out->engines[v].name, sizeof(out->engines[v].name), "%d", ids[v]);
    }

    ob_detect_collect_hints(path, hint_path, &out->hints);
    if (extra_hint_path && extra_hint_path[0] &&
        (!hint_path || strcmp(extra_hint_path, hint_path) != 0))
    {
        ob_detect_hints extra;
        ob_detect_collect_hints(extra_hint_path, extra_hint_path, &extra);
        merge_detect_hints(&out->hints, &extra);
    }

    if (!path || count <= 0)
    {
        snprintf(out->error, sizeof(out->error), "no input path or no engines");
        return 0;
    }

    key = source_key(path);
    i = key ? cache_slot(key) : -1;
    if (i >= 0)
    {
        *s = g_cache[i].scan;
        cached = 1;
    }
    else
    {
        if (!source_open(&src, path))
        {
            snprintf(out->error, sizeof(out->error), "cannot read '%s'", path);
            return 0;
        }
        out->is_folder = src.folder;
        scan_init(s);
        scan_source(&src, s);
        source_close(&src);
        if (key && cache_store(key, s))
            cached = 1;
        else
            cached = 0;
    }

    out->files_scanned = s->text_files + s->script_files;
    out->text_files = s->text_files;
    out->script_files = s->script_files;
    out->tokens = s->count;
    out->fab_calls = s->fab_calls;
    out->webm_files = s->webm_files;

    if (s->count > 0)
        known_any = (int *)calloc((size_t)s->count, sizeof(int));

    /* pass 1: is each token known by at least one engine? */
    for (i = 0; i < s->count; i++)
    {
        token_t *t = &s->tokens[i];
        int any = 0;
        if (t->cat == CAT_BUILTIN && is_userfunc(s, t->tok)) { known_any[i] = 0; continue; }
        for (v = 0; v < count; v++)
        {
            int vi = find_vocab_index(ids[v]);
            int k = vocab_has_idx(vi, t->cat, t->tok);
            any |= k;
        }
        known_any[i] = any;
    }

    /* pass 2: score each engine */
    for (v = 0; v < count; v++)
    {
        ob_engine_analysis *a = &out->engines[v];
        int vi = find_vocab_index(ids[v]);
        for (i = 0; i < s->count; i++)
        {
            token_t *t = &s->tokens[i];
            int k;
            if (!known_any || !known_any[i]) continue;
            k = vocab_has_idx(vi, t->cat, t->tok);
            if (k) continue;
            a->unknown_count++;
            if (t->cat < CAT_COUNT) a->unknown_by_category[t->cat]++;
            if (t->cat == CAT_BUILTIN) a->fatal_risk++;
            if (a->example_count < OB_DETECT_MAX_EXAMPLES)
            {
                snprintf(a->examples[a->example_count++], OB_DETECT_EXAMPLE_LEN,
                         "%s:%d: %s '%s'", t->file, t->line,
                         cat_names[t->cat], t->tok);
            }
        }
        if (s->video_wxh && ids[v] < 4000)
        {
            a->unknown_count++;
            if (a->example_count < OB_DETECT_MAX_EXAMPLES)
                snprintf(a->examples[a->example_count++], OB_DETECT_EXAMPLE_LEN,
                         "data/video.txt: 'video WxH' needs build 4xxx+");
        }
        fill_features(a, vi, s, out->webm_files, out->fab_calls);
        if (vi < 0)
        {
            /* no bundled vocabulary: never rank as a perfect match */
            a->unknown_count = s->count + 2;
            a->fatal_risk = s->count + 2;
            a->example_count = 0;
            a->feature_count = 0;
        }
    }

    recommend(out, ids, count, g_legacy);

    free(known_any);
    if (!cached)
        scan_free(s);
    return 1;
}

int ob_detect_analyze(const char *path, const char *hint_path,
                      const int *ids, const char *const *names, int count,
                      ob_detect_report *out)
{
    return ob_detect_analyze_hints(path, hint_path, NULL, ids, names, count, out);
}

void ob_detect_version_hints(const char *pak_path, const char *hint_path,
                             const char *extra_hint_path,
                             const int *ids, int count, ob_detect_result *out)
{
    ob_detect_report rep;
    int ok;

    memset(out, 0, sizeof(*out));
    out->version = count ? ids[count - 1] : -1;
    snprintf(out->reason, sizeof(out->reason), "could not read the pak, using the newest engine");
    if (count <= 0 || count > OB_DETECT_MAX_ENGINES) return;

    ok = ob_detect_analyze_hints(pak_path, hint_path, extra_hint_path,
                                 ids, NULL, count, &rep);
    out->webm_files = rep.webm_files;
    out->fab_calls = rep.fab_calls;
    if (!ok)
    {
        if (rep.error[0])
            snprintf(out->reason, sizeof(out->reason), "%s", rep.error);
        return;
    }
    out->version = rep.recommended_build;
    snprintf(out->reason, sizeof(out->reason), "%.*s",
             (int)sizeof(out->reason) - 1, rep.reason);
}

void ob_detect_version(const char *pak_path, const int *ids, int count, ob_detect_result *out)
{
    ob_detect_version_hints(pak_path, NULL, NULL, ids, count, out);
}

/* ------------------------------------------------------------------------ */
/* --list-characters                                                        */
/* ------------------------------------------------------------------------ */

typedef struct
{
    char name[128];
    char alias[128];
    char path[1024];
    char icon[1024];
    int secret;
    int know;
} list_character;

static void list_json_string(FILE *f, const char *s)
{
    ob_json_write(f, s, OB_JSON_NRT);
}

int ob_list_characters(const char *path, FILE *out)
{
    detect_source src;
    char *models;
    char *line;
    list_character *items = NULL;
    int count = 0, cap = 0;
    int ok = 0;

    if (!out)
        out = stdout;
    if (!path || !path[0] || !source_open(&src, path))
    {
        fputs("{\"source\":", out);
        list_json_string(out, path ? path : "");
        fputs(",\"error\":\"could not read the pak or folder\"}\n", out);
        return 1;
    }
    models = source_read(&src, "data/models.txt");
    if (!models)
    {
        fputs("{\"source\":", out);
        list_json_string(out, path);
        fputs(",\"count\":0,\"characters\":[],\"error\":\"data/models.txt not found\"}\n", out);
        source_close(&src);
        return 1;
    }

    line = models;
    while (line && *line)
    {
        char *next = strpbrk(line, "\r\n");
        char *w[4];
        int n;
        if (next)
        {
            *next++ = 0;
            while (*next == '\r' || *next == '\n') next++;
        }
        n = split_words(line, w, 4);
        if (n >= 3 && (ci_equal(w[0], "load") || ci_equal(w[0], "know")))
        {
            char model_rel[1024];
            char *meta;
            snprintf(model_rel, sizeof(model_rel), "%s", w[2]);
            normalize_path(model_rel);
            meta = source_read(&src, model_rel);
            if (meta)
            {
                int is_player = 0, secret = 0;
                char name[128] = "";
                char icon[1024] = "";
                char *mline = meta;
                while (mline && *mline)
                {
                    char *mnext = strpbrk(mline, "\r\n");
                    char *mw[3];
                    int mn;
                    if (mnext)
                    {
                        *mnext++ = 0;
                        while (*mnext == '\r' || *mnext == '\n') mnext++;
                    }
                    mn = split_words(mline, mw, 3);
                    if (mn >= 2)
                    {
                        if (ci_equal(mw[0], "type") && ci_equal(mw[1], "player"))
                            is_player = 1;
                        else if (ci_equal(mw[0], "secret"))
                            secret = atoi(mw[1]) != 0;
                        else if (ci_equal(mw[0], "icon"))
                            snprintf(icon, sizeof(icon), "%s", mw[1]);
                        else if (ci_equal(mw[0], "name") && !name[0])
                            snprintf(name, sizeof(name), "%s", mw[1]);
                    }
                    mline = mnext;
                }
                if (is_player)
                {
                    list_character *ni;
                    if (count >= cap)
                    {
                        int nc = cap ? cap * 2 : 32;
                        ni = (list_character *)realloc(items, (size_t)nc * sizeof(*items));
                        if (!ni)
                        {
                            free(meta);
                            break;
                        }
                        items = ni;
                        cap = nc;
                    }
                    memset(&items[count], 0, sizeof(items[count]));
                    snprintf(items[count].name, sizeof(items[count].name), "%s", name[0] ? name : w[1]);
                    snprintf(items[count].alias, sizeof(items[count].alias), "%s", w[1]);
                    snprintf(items[count].path, sizeof(items[count].path), "%s", w[2]);
                    snprintf(items[count].icon, sizeof(items[count].icon), "%s", icon);
                    items[count].secret = secret;
                    items[count].know = ci_equal(w[0], "know");
                    count++;
                }
                free(meta);
            }
        }
        line = next;
    }
    free(models);

    fputs("{\"source\":", out);
    list_json_string(out, path);
    fprintf(out, ",\"count\":%d,\"characters\":[", count);
    {
        int i;
        for (i = 0; i < count; i++)
        {
            if (i) fputc(',', out);
            fputs("{\"name\":", out);
            list_json_string(out, items[i].name);
            fputs(",\"alias\":", out);
            list_json_string(out, items[i].alias);
            fputs(",\"path\":", out);
            list_json_string(out, items[i].path);
            fputs(",\"icon\":", out);
            list_json_string(out, items[i].icon);
            fprintf(out, ",\"type\":\"player\",\"secret\":%s,\"hidden\":%s,\"load\":\"%s\"}",
                    items[i].secret ? "true" : "false",
                    (items[i].secret || items[i].know) ? "true" : "false",
                    items[i].know ? "know" : "load");
        }
    }
    fputs("]}\n", out);
    free(items);
    source_close(&src);
    ok = 1;
    return ok ? 0 : 1;
}

/* ------------------------------------------------------------------------ */
/* LNS games                                                                */
/* ------------------------------------------------------------------------ */

/* A line whose first word is `word` (case-insensitive). */
static int has_command_line(const char *text, const char *word)
{
    size_t n = strlen(word);
    const char *p = text;
    while (p && *p)
    {
        while (*p == ' ' || *p == '\t' || *p == '\r')
            p++;
        if (!strncasecmp(p, word, n) && (p[n] == ' ' || p[n] == '\t'))
            return 1;
        p = strchr(p, '\n');
        if (p)
            p++;
    }
    return 0;
}

int ob_detect_is_lns(const char *path, const char *hint_path)
{
    ob_detect_hints hints;
    detect_source src;
    int i, count, found = 0;

    ob_detect_collect_hints(path, hint_path ? hint_path : path, &hints);
    /* a declared build other than 6330 wins over the content */
    if (hints.override_build ||
        (hints.name_tag && hints.name_tag != 6330) ||
        (hints.log_build && hints.log_build != 6330) ||
        (hints.exe_build && hints.exe_build != 6330))
        return 0;
    if (!source_open(&src, path))
        return 0;
    count = source_count(&src);
    for (i = 0; i < count && !found; i++)
    {
        const char *name = source_name(&src, i);
        char *text;
        if (!name || !ci_strstr(name, "chars") || !ci_ends_with(name, ".txt"))
            continue;
        text = source_read(&src, name);
        if (!text)
            continue;
        found = has_command_line(text, "selectcol");
        free(text);
    }
    source_close(&src);
    return found;
}
