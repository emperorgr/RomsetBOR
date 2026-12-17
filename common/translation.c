/*
 * FartsBOR - UTF-8 translation table and --dump-text collector.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "fb_translation.h"

#define TR_BUCKETS  2048
#define DUMP_BUCKETS 4096

typedef struct tr_entry
{
    char *from;
    char *to;
    int section;                 /* 0 global, 1 scene, 2 script */
    struct tr_entry *next;
} tr_entry;

static tr_entry *tr_table[3][TR_BUCKETS];
static int tr_loaded;
static char tr_error[512];

typedef struct dump_entry
{
    char *text;
    struct dump_entry *next;
} dump_entry;

static dump_entry *dump_table[DUMP_BUCKETS];
static FILE *dump_fp;
static char dump_path[1024];

static unsigned hash_bytes(const char *s)
{
    unsigned h = 2166136261u;
    while (s && *s)
    {
        h ^= (unsigned char)*s++;
        h *= 16777619u;
    }
    return h;
}

static void set_error(const char *fmt, const char *arg)
{
    snprintf(tr_error, sizeof(tr_error), fmt, arg ? arg : "");
}

static char *dup_string(const char *s)
{
    size_t n;
    char *p;
    if (!s)
        s = "";
    n = strlen(s);
    p = (char *)malloc(n + 1);
    if (!p)
        return NULL;
    memcpy(p, s, n + 1);
    return p;
}

/* ------------------------------------------------------------------ parse */

static char *tr_trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static char *tr_unescape(const char *s)
{
    size_t n, i, j = 0;
    char *out;

    if (!s)
        return dup_string("");
    n = strlen(s);
    out = (char *)malloc(n + 1);
    if (!out)
        return NULL;
    for (i = 0; i < n; i++)
    {
        if (s[i] != '\\' || i + 1 >= n)
        {
            out[j++] = s[i];
            continue;
        }
        i++;
        switch (s[i])
        {
        case 'n': out[j++] = '\n'; break;
        case 'r': out[j++] = '\r'; break;
        case 't': out[j++] = '\t'; break;
        case 's': out[j++] = ' '; break;
        case '\\': out[j++] = '\\'; break;
        case '=': out[j++] = '='; break;
        case '#': out[j++] = '#'; break;
        case ';': out[j++] = ';'; break;
        default: out[j++] = s[i]; break;
        }
    }
    out[j] = 0;
    return out;
}

static void free_section(int section)
{
    int i;
    for (i = 0; i < TR_BUCKETS; i++)
    {
        tr_entry *e = tr_table[section][i];
        while (e)
        {
            tr_entry *next = e->next;
            free(e->from);
            free(e->to);
            free(e);
            e = next;
        }
        tr_table[section][i] = NULL;
    }
}

void fb_translation_clear(void)
{
    int s;
    for (s = 0; s < 3; s++)
        free_section(s);
    tr_loaded = 0;
    tr_error[0] = 0;
}

static int add_entry(int section, const char *from, const char *to)
{
    unsigned h;
    tr_entry *e;

    if (!from || !*from)
        return 1;
    h = hash_bytes(from) % TR_BUCKETS;
    for (e = tr_table[section][h]; e; e = e->next)
    {
        if (!strcmp(e->from, from))
        {
            char *copy = dup_string(to ? to : "");
            if (!copy)
                return 0;
            free(e->to);
            e->to = copy;
            return 1;
        }
    }
    e = (tr_entry *)calloc(1, sizeof(*e));
    if (!e)
        return 0;
    e->from = dup_string(from);
    e->to = dup_string(to ? to : "");
    e->section = section;
    if (!e->from || !e->to)
    {
        free(e->from);
        free(e->to);
        free(e);
        return 0;
    }
    e->next = tr_table[section][h];
    tr_table[section][h] = e;
    return 1;
}

int fb_translation_load(const char *path)
{
    FILE *f;
    long size;
    char *data, *p;
    int section = 0;
    unsigned lineno = 0;

    fb_translation_clear();
    if (!path || !path[0])
        return 0;
    f = fopen(path, "rb");
    if (!f)
    {
        set_error("cannot open translation file '%s'", path);
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0)
    {
        fclose(f);
        set_error("cannot seek translation file '%s'", path);
        return 0;
    }
    size = ftell(f);
    if (size < 0 || size > 16 * 1024 * 1024)
    {
        fclose(f);
        set_error("translation file too large or unreadable '%s'", path);
        return 0;
    }
    rewind(f);
    data = (char *)malloc((size_t)size + 1);
    if (!data)
    {
        fclose(f);
        set_error("out of memory reading '%s'", path);
        return 0;
    }
    if (size > 0 && fread(data, 1, (size_t)size, f) != (size_t)size)
    {
        free(data);
        fclose(f);
        set_error("cannot read translation file '%s'", path);
        return 0;
    }
    fclose(f);
    data[size] = 0;
    p = data;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB &&
        (unsigned char)p[2] == 0xBF)
        p += 3;

    while (*p)
    {
        char *line = p;
        char *nl = strchr(p, '\n');
        char *eq = NULL, *scan;
        int escaped = 0;

        lineno++;
        if (nl)
        {
            *nl = 0;
            p = nl + 1;
        }
        else
            p += strlen(p);
        if (*line && line[strlen(line) - 1] == '\r')
            line[strlen(line) - 1] = 0;
        line = tr_trim(line);
        if (!*line || *line == '#' || *line == ';')
            continue;
        if (*line == '[')
        {
            char *end = strchr(line, ']');
            if (end)
                *end = 0;
            if (!strcmp(line + 1, "scene") || !strcmp(line + 1, "SCENE"))
                section = 1;
            else if (!strcmp(line + 1, "script") || !strcmp(line + 1, "SCRIPT"))
                section = 2;
            else
                section = 0;
            continue;
        }
        for (scan = line; *scan; scan++)
        {
            if (escaped)
            {
                escaped = 0;
                continue;
            }
            if (*scan == '\\')
            {
                escaped = 1;
                continue;
            }
            if (*scan == '=')
            {
                eq = scan;
                break;
            }
        }
        if (!eq)
            continue;
        *eq = 0;
        {
            char *from = tr_unescape(tr_trim(line));
            char *to = tr_unescape(tr_trim(eq + 1));
            if (!from || !to || !add_entry(section, from, to))
            {
                free(from);
                free(to);
                free(data);
                fb_translation_clear();
                set_error("out of memory parsing '%s'", path);
                return 0;
            }
            free(from);
            free(to);
        }
    }
    free(data);
    tr_loaded = 1;
    return 1;
}

int fb_translation_loaded(void)
{
    return tr_loaded;
}

const char *fb_translation_error(void)
{
    return tr_error;
}

/* --------------------------------------------------------- transliteration */

static int cp_to_ascii(unsigned cp, char out[8])
{
    /* Latin-1 and common punctuation. Unknown code points become '?'. */
    if (cp < 0x80)
    {
        out[0] = (char)cp;
        out[1] = 0;
        return 1;
    }
    if (cp == 0xA0) { out[0] = ' '; out[1] = 0; return 1; }
    if (cp == 0xA1) { out[0] = '!'; out[1] = 0; return 1; }
    if (cp == 0xA3) { memcpy(out, "GBP", 3); out[3] = 0; return 3; }
    if (cp == 0xA5) { memcpy(out, "JPY", 3); out[3] = 0; return 3; }
    if (cp == 0xA9) { memcpy(out, "(c)", 3); out[3] = 0; return 3; }
    if (cp == 0xAE) { memcpy(out, "(R)", 3); out[3] = 0; return 3; }
    if (cp == 0xAB) { memcpy(out, "<<", 2); out[2] = 0; return 2; }
    if (cp == 0xBB) { memcpy(out, ">>", 2); out[2] = 0; return 2; }
    if (cp == 0xB0) { memcpy(out, "deg", 3); out[3] = 0; return 3; }
    if (cp == 0xB1) { memcpy(out, "+/-", 3); out[3] = 0; return 3; }
    if (cp == 0xB7) { out[0] = '-'; out[1] = 0; return 1; }
    if (cp == 0xD7) { out[0] = 'x'; out[1] = 0; return 1; }
    if (cp == 0xF7) { out[0] = '/'; out[1] = 0; return 1; }

    if (cp == 0xC6) { memcpy(out, "AE", 2); out[2] = 0; return 2; }
    if (cp == 0xE6) { memcpy(out, "ae", 2); out[2] = 0; return 2; }
    if (cp == 0xD0) { out[0] = 'D'; out[1] = 0; return 1; }
    if (cp == 0xF0) { out[0] = 'd'; out[1] = 0; return 1; }
    if (cp == 0xDE) { memcpy(out, "TH", 2); out[2] = 0; return 2; }
    if (cp == 0xFE) { memcpy(out, "th", 2); out[2] = 0; return 2; }
    if (cp == 0xDF) { memcpy(out, "ss", 2); out[2] = 0; return 2; }
    if (cp == 0xD8) { out[0] = 'O'; out[1] = 0; return 1; }
    if (cp == 0xF8) { out[0] = 'o'; out[1] = 0; return 1; }

    if ((cp >= 0xC0 && cp <= 0xC5) || cp == 0xC7 || cp == 0xCC ||
        cp == 0xCE || cp == 0xD1 || cp == 0xD2 || cp == 0xD3 ||
        cp == 0xD4 || cp == 0xD5 || cp == 0xD9 || cp == 0xDA ||
        cp == 0xDB || cp == 0xDC)
    {
        static const char *map = "AAAAAACIIIINOOOOUUUU";
        /* handled below by explicit ranges instead */
        (void)map;
    }
    if (cp >= 0xC0 && cp <= 0xC5) { out[0] = 'A'; out[1] = 0; return 1; }
    if (cp == 0xC7) { out[0] = 'C'; out[1] = 0; return 1; }
    if (cp >= 0xC8 && cp <= 0xCB) { out[0] = 'E'; out[1] = 0; return 1; }
    if (cp >= 0xCC && cp <= 0xCF) { out[0] = 'I'; out[1] = 0; return 1; }
    if (cp == 0xD1) { out[0] = 'N'; out[1] = 0; return 1; }
    if (cp >= 0xD2 && cp <= 0xD6) { out[0] = 'O'; out[1] = 0; return 1; }
    if (cp >= 0xD9 && cp <= 0xDC) { out[0] = 'U'; out[1] = 0; return 1; }
    if (cp == 0xDD) { out[0] = 'Y'; out[1] = 0; return 1; }
    if (cp >= 0xE0 && cp <= 0xE5) { out[0] = 'a'; out[1] = 0; return 1; }
    if (cp == 0xE7) { out[0] = 'c'; out[1] = 0; return 1; }
    if (cp >= 0xE8 && cp <= 0xEB) { out[0] = 'e'; out[1] = 0; return 1; }
    if (cp >= 0xEC && cp <= 0xEF) { out[0] = 'i'; out[1] = 0; return 1; }
    if (cp == 0xF1) { out[0] = 'n'; out[1] = 0; return 1; }
    if (cp >= 0xF2 && cp <= 0xF6) { out[0] = 'o'; out[1] = 0; return 1; }
    if (cp >= 0xF9 && cp <= 0xFC) { out[0] = 'u'; out[1] = 0; return 1; }
    if (cp == 0xFD || cp == 0xFF) { out[0] = 'y'; out[1] = 0; return 1; }

    /* Latin Extended-A: strip the common diacritics to a base letter. */
    if ((cp >= 0x100 && cp <= 0x17F))
    {
        static const unsigned base[] = {
            'A','a','A','a','A','a','C','c','C','c','C','c','C','c',
            'D','d','D','d','E','e','E','e','E','e','E','e','E','e',
            'G','g','G','g','G','g','G','g','H','h','H','h','I','i',
            'I','i','I','i','I','i','I','i','I','i','I','i','J','j',
            'K','k','K','k','K','k','L','l','L','l','L','l','L','l',
            'L','l','N','n','N','n','N','n','N','n','O','o','O','o',
            'O','o','O','o','R','r','R','r','R','r','R','r','S','s',
            'S','s','S','s','S','s','T','t','T','t','T','t','U','u',
            'U','u','U','u','U','u','U','u','U','u','U','u','W','w',
            'Y','y','Y','Z','z','Z','z','Z','z','s','<' ,'>'
        };
        size_t idx = (size_t)(cp - 0x100);
        if (idx < sizeof(base) / sizeof(base[0]))
        {
            out[0] = (char)base[idx];
            out[1] = 0;
            return 1;
        }
    }

    /* typographic punctuation and arrows */
    if (cp == 0x2010 || cp == 0x2011 || cp == 0x2012 || cp == 0x2013 ||
        cp == 0x2014 || cp == 0x2015 || cp == 0x2212)
    {
        out[0] = '-'; out[1] = 0; return 1;
    }
    if (cp == 0x2018 || cp == 0x2019 || cp == 0x201A || cp == 0x201B)
    {
        out[0] = '\''; out[1] = 0; return 1;
    }
    if (cp == 0x201C || cp == 0x201D || cp == 0x201E || cp == 0x201F)
    {
        out[0] = '"'; out[1] = 0; return 1;
    }
    if (cp == 0x2022) { out[0] = '*'; out[1] = 0; return 1; }
    if (cp == 0x2026) { memcpy(out, "...", 3); out[3] = 0; return 3; }
    if (cp == 0x20AC) { memcpy(out, "EUR", 3); out[3] = 0; return 3; }
    if (cp == 0x2190) { out[0] = '<'; out[1] = 0; return 1; }
    if (cp == 0x2192) { out[0] = '>'; out[1] = 0; return 1; }
    if (cp == 0x2191) { out[0] = '^'; out[1] = 0; return 1; }
    if (cp == 0x2193) { out[0] = 'v'; out[1] = 0; return 1; }

    out[0] = '?';
    out[1] = 0;
    return 1;
}

/* Decode one UTF-8 code point. Returns bytes consumed (>=1). */
static int utf8_decode(const unsigned char *s, size_t len, unsigned *cp)
{
    unsigned c = s[0];
    if (c < 0x80)
    {
        *cp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0 && len >= 2 && (s[1] & 0xC0) == 0x80)
    {
        *cp = ((c & 0x1F) << 6) | (s[1] & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && len >= 3 && (s[1] & 0xC0) == 0x80 &&
        (s[2] & 0xC0) == 0x80)
    {
        *cp = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && len >= 4 && (s[1] & 0xC0) == 0x80 &&
        (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80)
    {
        *cp = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) |
              ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        return 4;
    }
    *cp = '?';
    return 1;
}

static void transliterate(const char *in, char *out, size_t size)
{
    size_t used = 0;
    const unsigned char *s = (const unsigned char *)in;
    size_t len = in ? strlen(in) : 0;

    if (!size)
        return;
    while (len > 0)
    {
        unsigned cp;
        char ascii[8];
        int consumed = utf8_decode(s, len, &cp);
        int n = cp_to_ascii(cp, ascii);
        int i;
        for (i = 0; i < n && used + 1 < size; i++)
            out[used++] = ascii[i];
        s += consumed;
        len -= (size_t)consumed;
    }
    out[used] = 0;
}

const char *fb_translation_apply(const char *text, char *buffer, size_t size)
{
    const tr_entry *e;
    unsigned h;
    int section;

    if (!text)
        return "";
    if (!tr_loaded || !buffer || size == 0)
        return text;
    h = hash_bytes(text) % TR_BUCKETS;
    for (section = 2; section >= 0; section--)
    {
        for (e = tr_table[section][h]; e; e = e->next)
        {
            if (!strcmp(e->from, text))
            {
                transliterate(e->to, buffer, size);
                return buffer;
            }
        }
    }
    return text;
}

/* --------------------------------------------------------------- dump text */

static void dump_free_all(void)
{
    int i;
    for (i = 0; i < DUMP_BUCKETS; i++)
    {
        dump_entry *e = dump_table[i];
        while (e)
        {
            dump_entry *next = e->next;
            free(e->text);
            free(e);
            e = next;
        }
        dump_table[i] = NULL;
    }
}

int fb_text_dump_open(const char *path)
{
    fb_text_dump_close();
    if (!path || !path[0])
        return 0;
    dump_fp = fopen(path, "wb");
    if (!dump_fp)
        return 0;
    snprintf(dump_path, sizeof(dump_path), "%s", path);
    return 1;
}

void fb_text_dump_close(void)
{
    if (dump_fp)
    {
        fflush(dump_fp);
        fclose(dump_fp);
        dump_fp = NULL;
    }
    dump_free_all();
    dump_path[0] = 0;
}

int fb_text_dump_active(void)
{
    return dump_fp != NULL;
}

const char *fb_text_dump_path(void)
{
    return dump_path;
}

void fb_text_dump_flush(void)
{
    if (dump_fp)
        fflush(dump_fp);
}

void fb_text_dump_record(const char *text)
{
    unsigned h;
    dump_entry *e;
    const char *p;

    if (!dump_fp || !text || !*text)
        return;
    h = hash_bytes(text) % DUMP_BUCKETS;
    for (e = dump_table[h]; e; e = e->next)
        if (!strcmp(e->text, text))
            return;

    e = (dump_entry *)calloc(1, sizeof(*e));
    if (!e)
        return;
    e->text = dup_string(text);
    if (!e->text)
    {
        free(e);
        return;
    }
    e->next = dump_table[h];
    dump_table[h] = e;

    for (p = text; *p; p++)
    {
        switch (*p)
        {
        case '\\': fputs("\\\\", dump_fp); break;
        case '\n': fputs("\\n", dump_fp); break;
        case '\r': fputs("\\r", dump_fp); break;
        case '=':  fputs("\\=", dump_fp); break;
        case '\t': fputs("\\t", dump_fp); break;
        default:   fputc((unsigned char)*p, dump_fp); break;
        }
    }
    fputc('\n', dump_fp);
    fflush(dump_fp);
}
