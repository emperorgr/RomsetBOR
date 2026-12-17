/*
 * FartsBOR - read-only asset extraction from .pak files or unpacked folders.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#endif

#include "stb_image.h"
#include "stb_image_write.h"
#include "asset_extract.h"

typedef struct
{
    char *name;          /* original relative path */
    char *full;          /* folder only */
    unsigned int offset;
    unsigned int length;
} asset_entry;

typedef struct
{
    asset_entry *entries;
    int count;
    int cap;
    int is_pak;
    FILE *file;
    long size;
} asset_source;

typedef struct
{
    char *path;
    char *type;
    int usage;
} asset_ref;

typedef struct
{
    asset_ref *items;
    int count;
    int cap;
} asset_list;

static void *xrealloc(void *p, size_t n)
{
    return realloc(p, n);
}

static char *xstrdup(const char *s)
{
    size_t n = strlen(s ? s : "");
    char *p = (char *)malloc(n + 1);
    if (p)
        memcpy(p, s ? s : "", n + 1);
    return p;
}

static void path_norm(const char *in, char *out, size_t size)
{
    size_t n = 0;
    for (; in && *in && n + 1 < size; in++)
    {
        unsigned char c = (unsigned char)*in;
        if (c == '\\')
            c = '/';
        out[n++] = (char)tolower(c);
    }
    out[n] = 0;
}

static int has_image_ext(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot)
        return 0;
    dot++;
    return !strcasecmp(dot, "png") || !strcasecmp(dot, "gif") ||
           !strcasecmp(dot, "bmp") || !strcasecmp(dot, "jpg") ||
           !strcasecmp(dot, "jpeg") || !strcasecmp(dot, "tga") ||
           !strcasecmp(dot, "psd") || !strcasecmp(dot, "hdr") ||
           !strcasecmp(dot, "pic") || !strcasecmp(dot, "pnm");
}

static int source_add(asset_source *src, const char *name, const char *full,
                      unsigned int offset, unsigned int length)
{
    asset_entry *e;
    if (src->count >= src->cap)
    {
        int cap = src->cap ? src->cap * 2 : 512;
        asset_entry *p = (asset_entry *)xrealloc(src->entries, (size_t)cap * sizeof(*p));
        if (!p)
            return 0;
        src->entries = p;
        src->cap = cap;
    }
    e = &src->entries[src->count++];
    memset(e, 0, sizeof(*e));
    e->name = xstrdup(name);
    e->full = xstrdup(full);
    e->offset = offset;
    e->length = length;
    return e->name && e->full;
}

static int pak_open(asset_source *src, const char *path)
{
    FILE *f = fopen(path, "rb");
    long size;
    unsigned char tail[4];
    unsigned int start, pos;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    if (size < 16)
    {
        fclose(f);
        return 0;
    }
    fseek(f, size - 4, SEEK_SET);
    if (fread(tail, 1, 4, f) != 4)
    {
        fclose(f);
        return 0;
    }
    start = (unsigned int)tail[0] | ((unsigned int)tail[1] << 8) |
            ((unsigned int)tail[2] << 16) | ((unsigned int)tail[3] << 24);
    if (start < 8 || (long)start >= size - 4)
    {
        fclose(f);
        return 0;
    }
    src->is_pak = 1;
    src->file = f;
    src->size = size;
    pos = 0;
    fseek(f, start, SEEK_SET);
    while ((long)start + (long)pos + 12 < size - 4)
    {
        unsigned char hdr[12];
        unsigned int len, off, dlen, name_len;
        char name[4096];
        if (fread(hdr, 1, 12, f) != 12)
            break;
        len = (unsigned int)hdr[0] | ((unsigned int)hdr[1] << 8) |
              ((unsigned int)hdr[2] << 16) | ((unsigned int)hdr[3] << 24);
        off = (unsigned int)hdr[4] | ((unsigned int)hdr[5] << 8) |
              ((unsigned int)hdr[6] << 16) | ((unsigned int)hdr[7] << 24);
        dlen = (unsigned int)hdr[8] | ((unsigned int)hdr[9] << 8) |
               ((unsigned int)hdr[10] << 16) | ((unsigned int)hdr[11] << 24);
        if (len <= 12 || len > 4096 || off + dlen > start)
            break;
        name_len = len - 12;
        if (name_len >= sizeof(name))
            name_len = sizeof(name) - 1;
        if (fread(name, 1, name_len, f) != name_len)
            break;
        name[name_len] = 0;
        source_add(src, name, name, off, dlen);
        pos += len;
        fseek(f, (long)start + (long)pos, SEEK_SET);
    }
    return src->count > 0;
}

#ifdef _WIN32
static void scan_folder(asset_source *src, const char *root, const char *rel)
{
    char pattern[1200];
    char sub[1200];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    snprintf(pattern, sizeof(pattern), "%s\\*", root);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do
    {
        char full[1200];
        char child[1200];
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
            continue;
        snprintf(full, sizeof(full), "%s\\%s", root, fd.cFileName);
        snprintf(child, sizeof(child), "%s%s%s", rel, rel[0] ? "/" : "", fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            scan_folder(src, full, child);
        else
            source_add(src, child, full, 0, (unsigned int)fd.nFileSizeLow);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    (void)sub;
}
#else
static void scan_folder(asset_source *src, const char *root, const char *rel)
{
    (void)src; (void)root; (void)rel;
}
#endif

static void source_close(asset_source *src)
{
    int i;
    if (src->file)
        fclose(src->file);
    for (i = 0; i < src->count; i++)
    {
        free(src->entries[i].name);
        free(src->entries[i].full);
    }
    free(src->entries);
    memset(src, 0, sizeof(*src));
}

static int source_read(asset_source *src, asset_entry *e,
                       unsigned char **data, int *len)
{
    unsigned char *p;
    *data = NULL;
    *len = 0;
    if (!e || e->length == 0)
        return 0;
    p = (unsigned char *)malloc(e->length);
    if (!p)
        return 0;
    if (src->is_pak)
    {
        fseek(src->file, (long)e->offset, SEEK_SET);
        if (fread(p, 1, e->length, src->file) != e->length)
        {
            free(p);
            return 0;
        }
    }
    else
    {
        FILE *f = fopen(e->full, "rb");
        if (!f)
        {
            free(p);
            return 0;
        }
        if (fread(p, 1, e->length, f) != e->length)
        {
            fclose(f);
            free(p);
            return 0;
        }
        fclose(f);
    }
    *data = p;
    *len = (int)e->length;
    return 1;
}

static asset_entry *source_find(asset_source *src, const char *path)
{
    char want[1200], got[1200];
    int i;
    path_norm(path, want, sizeof(want));
    for (i = 0; i < src->count; i++)
    {
        path_norm(src->entries[i].name, got, sizeof(got));
        if (!strcmp(got, want))
            return &src->entries[i];
    }
    return NULL;
}

static void list_add(asset_list *list, const char *path, const char *type)
{
    char want[1200], got[1200];
    int i;
    if (!path || !*path)
        return;
    path_norm(path, want, sizeof(want));
    for (i = 0; i < list->count; i++)
    {
        path_norm(list->items[i].path, got, sizeof(got));
        if (!strcmp(got, want))
        {
            list->items[i].usage++;
            return;
        }
    }
    if (list->count >= list->cap)
    {
        int cap = list->cap ? list->cap * 2 : 256;
        asset_ref *p = (asset_ref *)xrealloc(list->items, (size_t)cap * sizeof(*p));
        if (!p)
            return;
        list->items = p;
        list->cap = cap;
    }
    list->items[list->count].path = xstrdup(path);
    list->items[list->count].type = xstrdup(type);
    list->items[list->count].usage = 1;
    list->count++;
}

static void list_free(asset_list *list)
{
    int i;
    for (i = 0; i < list->count; i++)
    {
        free(list->items[i].path);
        free(list->items[i].type);
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static const char *ci_find(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n)
        return hay;
    for (; hay && *hay; hay++)
        if (!strncasecmp(hay, needle, n))
            return hay;
    return NULL;
}

static int base_has(const char *path, const char *needle)
{
    const char *base = strrchr(path, '/');
    if (!base) base = strrchr(path, '\\');
    base = base ? base + 1 : path;
    return ci_find(base, needle) != NULL;
}

static void collect_assets(asset_source *src, asset_list *list)
{
    int i;
    for (i = 0; i < src->count; i++)
    {
        char lower[1200];
        const char *name = src->entries[i].name;
        path_norm(name, lower, sizeof(lower));
        if (!has_image_ext(lower))
            continue;
        if (strstr(lower, "data/bgs/") || strstr(lower, "data/scenes/"))
            list_add(list, name, strstr(lower, "data/scenes/") ? "scene" : "background");
        if (base_has(lower, "logo") || base_has(lower, "title"))
            list_add(list, name, "logo");
    }
    for (i = 0; i < src->count; i++)
    {
        char lower[1200];
        const char *name = src->entries[i].name;
        path_norm(name, lower, sizeof(lower));
        if (!(strstr(lower, ".txt") || strstr(lower, ".c") || strstr(lower, ".h")))
            continue;
        {
            unsigned char *data = NULL;
            int len = 0;
            char *text, *line;
            if (!source_read(src, &src->entries[i], &data, &len) || len > 2 * 1024 * 1024)
            {
                free(data);
                continue;
            }
            text = (char *)malloc((size_t)len + 1);
            if (!text)
            {
                free(data);
                continue;
            }
            memcpy(text, data, (size_t)len);
            text[len] = 0;
            free(data);
            line = text;
            while (*line)
            {
                char *nl = strchr(line, '\n');
                char *next = nl ? nl + 1 : line + strlen(line);
                char save = nl ? *nl : 0;
                char *p, *tok, *end;
                if (nl) *nl = 0;
                p = line;
                while (*p && isspace((unsigned char)*p)) p++;
                tok = p;
                while (*p && !isspace((unsigned char)*p)) p++;
                end = p;
                while (*p && isspace((unsigned char)*p)) p++;
                if (*p)
                {
                    char key[32];
                    size_t kn = (size_t)(end - tok);
                    if (kn >= sizeof(key)) kn = sizeof(key) - 1;
                    memcpy(key, tok, kn);
                    key[kn] = 0;
                    for (kn = 0; key[kn]; kn++)
                        key[kn] = (char)tolower((unsigned char)key[kn]);
                    if (!strcmp(key, "icon") || !strcmp(key, "select") ||
                        !strcmp(key, "selectimage") || !strcmp(key, "portrait") ||
                        !strcmp(key, "image") || !strcmp(key, "background"))
                    {
                        char path[1200];
                        size_t n = 0;
                        while (*p && !isspace((unsigned char)*p) && *p != '"' &&
                               *p != '\'' && n + 1 < sizeof(path))
                            path[n++] = *p++;
                        path[n] = 0;
                        if (has_image_ext(path))
                            list_add(list, path,
                                     !strcmp(key, "background") ? "background" : "character");
                    }
                }
                if (nl) *nl = save;
                line = next;
            }
            free(text);
        }
    }
}

static void make_dir(const char *path)
{
    char buf[1200];
    size_t i, n;
    snprintf(buf, sizeof(buf), "%s", path);
    n = strlen(buf);
    for (i = 1; i < n; i++)
    {
        if (buf[i] == '/' || buf[i] == '\\')
        {
            char save = buf[i];
            buf[i] = 0;
#ifdef _WIN32
            _mkdir(buf);
#else
            mkdir(buf, 0777);
#endif
            buf[i] = save;
        }
    }
#ifdef _WIN32
    _mkdir(buf);
#else
    mkdir(buf, 0777);
#endif
}

static int safe_rel(const char *in, char *out, size_t size)
{
    size_t n = 0;
    const char *p = in;
    if (!in || !*in)
        return 0;
    while (*p == '/' || *p == '\\')
        p++;
    for (; *p && n + 1 < size; p++)
    {
        char c = *p == '\\' ? '/' : *p;
        if (c == '.' && p[1] == '.')
            return 0;
        out[n++] = c;
    }
    out[n] = 0;
    {
        char *dot = strrchr(out, '.');
        if (dot && !strchr(dot, '/'))
            snprintf(dot, size - (size_t)(dot - out), ".png");
    }
    return 1;
}

static void json_string(FILE *f, const char *s)
{
    fputc('"', f);
    for (; s && *s; s++)
    {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\')
            fprintf(f, "\\%c", c);
        else if (c < 0x20)
            fprintf(f, "\\u%04x", c);
        else
            fputc(c, f);
    }
    fputc('"', f);
}

int asset_extract_run(const char *source, const char *outdir)
{
    asset_source src;
    asset_list list;
    FILE *json;
    char outpath[1200];
    int i, exported = 0;

    memset(&src, 0, sizeof(src));
    memset(&list, 0, sizeof(list));
    if (!source || !outdir)
        return 1;
#ifdef _WIN32
    if (GetFileAttributesA(source) != INVALID_FILE_ATTRIBUTES &&
        (GetFileAttributesA(source) & FILE_ATTRIBUTE_DIRECTORY))
        scan_folder(&src, source, "");
    else
#endif
        pak_open(&src, source);
    if (src.count == 0)
    {
        fprintf(stderr, "extract: no files found in %s\n", source);
        source_close(&src);
        return 1;
    }
    collect_assets(&src, &list);
    make_dir(outdir);
    snprintf(outpath, sizeof(outpath), "%s/assets.json", outdir);
    json = fopen(outpath, "wb");
    if (json)
        fprintf(json, "[\n");
    for (i = 0; i < list.count; i++)
    {
        asset_entry *e = source_find(&src, list.items[i].path);
        unsigned char *data = NULL;
        int len = 0, w = 0, h = 0, comp = 0;
        unsigned char *rgba;
        char rel[1200], out[1400];
        if (!e)
            continue;
        if (!source_read(&src, e, &data, &len))
            continue;
        rgba = stbi_load_from_memory(data, len, &w, &h, &comp, 4);
        free(data);
        if (!rgba)
        {
            fprintf(stderr, "extract: cannot decode %s\n", e->name);
            continue;
        }
        if (!safe_rel(e->name, rel, sizeof(rel)))
        {
            stbi_image_free(rgba);
            continue;
        }
        snprintf(out, sizeof(out), "%s/%s", outdir, rel);
        {
            char dir[1400];
            snprintf(dir, sizeof(dir), "%s", out);
            {
                char *slash = strrchr(dir, '/');
                if (slash) *slash = 0;
                make_dir(dir);
            }
        }
        if (!stbi_write_png(out, w, h, 4, rgba, w * 4))
        {
            fprintf(stderr, "extract: cannot write %s\n", out);
            stbi_image_free(rgba);
            continue;
        }
        stbi_image_free(rgba);
        exported++;
        if (json)
        {
            if (exported > 1)
                fprintf(json, ",\n");
            fprintf(json, "  {\"type\":");
            json_string(json, list.items[i].type);
            fprintf(json, ",\"source\":");
            json_string(json, e->name);
            fprintf(json, ",\"output\":");
            json_string(json, rel);
            fprintf(json, ",\"width\":%d,\"height\":%d,\"bytes\":%d}",
                    w, h, (int)e->length);
        }
    }
    if (json)
    {
        fprintf(json, "\n]\n");
        fclose(json);
    }
    fprintf(stderr, "extract: %d asset(s) from %s -> %s\n", exported, source, outdir);
    list_free(&list);
    source_close(&src);
    return 0;
}
