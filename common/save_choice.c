/*
 * RomsetBOR - setting, per-game memory and engine choice for the "save states
 * question" (see save_choice.h and docs/save-question.md).
 */
#ifndef _WIN32
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "save_choice.h"
#include "known_games.h"

#define SC_MAX_ENTRIES 20000
#define SC_LINE_MAX (SC_KEY_MAX + 32)

static const char *const answer_names[] = { "", "yes", "no", "failed", "pending" };

static int same_word(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b))
    {
        a++;
        b++;
    }
    return !*a && !*b;
}

int sc_mode_parse(const char *text)
{
    if (!text)
        return -1;
    if (same_word(text, "ask"))
        return SC_ASK;
    if (same_word(text, "always"))
        return SC_ALWAYS;
    if (same_word(text, "never"))
        return SC_NEVER;
    return -1;
}

const char *sc_mode_name(int mode)
{
    return mode == SC_ALWAYS ? "always" : (mode == SC_NEVER ? "never" : "ask");
}

/* Writes `len` bytes to path through a temporary file, so that a crash or a
 * full disk leaves the old file. */
static int replace_file(const char *path, const char *data, size_t len)
{
    char tmp[2100];
    FILE *f;
    int ok;

    if (strlen(path) + 5 >= sizeof(tmp))
        return 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f)
        return 0;
    ok = !len || fwrite(data, 1, len, f) == len;
    if (fclose(f) != 0)
        ok = 0;
    if (ok)
    {
#ifdef _WIN32
        ok = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
        ok = rename(tmp, path) == 0;
#endif
    }
    if (!ok)
        remove(tmp);
    return ok;
}

typedef struct
{
    char *p;
    size_t len, cap;
    int bad;
} sc_buf;

static void buf_add(sc_buf *b, const char *s, size_t n)
{
    if (b->bad)
        return;
    if (b->len + n + 1 > b->cap)
    {
        size_t cap = (b->len + n + 1) * 2 + 256;
        char *p = (char *)realloc(b->p, cap);
        if (!p)
        {
            b->bad = 1;
            return;
        }
        b->p = p;
        b->cap = cap;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
}

static void buf_str(sc_buf *b, const char *s)
{
    buf_add(b, s, strlen(s));
}

int sc_config_set(const char *path, const char *key, const char *value)
{
    FILE *f;
    sc_buf out = { 0 };
    char *data = NULL;
    size_t size = 0, pos = 0, klen;
    int done = 0, ok;

    if (!path || !path[0] || !key || !value)
        return 0;
    klen = strlen(key);
    f = fopen(path, "rb");
    if (f)
    {
        long n;
        if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || n > (16L << 20) ||
            fseek(f, 0, SEEK_SET) != 0)
        {
            fclose(f);
            return 0;
        }
        data = (char *)malloc((size_t)n + 1);
        if (!data || fread(data, 1, (size_t)n, f) != (size_t)n)
        {
            free(data);
            fclose(f);
            return 0;
        }
        size = (size_t)n;
        fclose(f);
    }
    while (pos < size)
    {
        const char *line = data + pos;
        const char *nl = (const char *)memchr(line, '\n', size - pos);
        size_t len = nl ? (size_t)(nl - line) + 1 : size - pos;
        size_t i = 0, k = 0;

        if (pos == 0 && len >= 3 && !memcmp(line, "\xEF\xBB\xBF", 3))
            i = 3;
        while (i < len && (line[i] == ' ' || line[i] == '\t'))
            i++;
        /* the config reader treats '-' as '_' and ignores case */
        while (k < klen && i < len)
        {
            int c = line[i] == '-' ? '_' : tolower((unsigned char)line[i]);
            if (c != key[k])
                break;
            i++;
            k++;
        }
        while (i < len && (line[i] == ' ' || line[i] == '\t'))
            i++;
        if (k == klen && i < len && line[i] == '=')
        {
            if (!done)
            {
                buf_add(&out, line, pos == 0 && !memcmp(line, "\xEF\xBB\xBF", len < 3 ? len : 3) ? 3 : 0);
                buf_str(&out, key);
                buf_str(&out, "=");
                buf_str(&out, value);
                buf_str(&out, len >= 2 && nl && line[len - 2] == '\r' ? "\r\n" : "\n");
                done = 1;
            }
        }
        else
            buf_add(&out, line, len);
        pos += len;
    }
    if (!done)
    {
        if (out.len && out.p[out.len - 1] != '\n')
            buf_str(&out, "\n");
        buf_str(&out, key);
        buf_str(&out, "=");
        buf_str(&out, value);
        buf_str(&out, "\n");
    }
    ok = !out.bad && replace_file(path, out.p ? out.p : "", out.len);
    free(out.p);
    free(data);
    return ok;
}

int sc_config_remove_prefix(const char *path, const char *prefix)
{
    FILE *f;
    sc_buf out = { 0 };
    char *data;
    size_t size, pos = 0, plen;
    long n;
    int ok;

    if (!path || !path[0] || !prefix || !prefix[0])
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 1;           /* nothing to remove */
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || n > (16L << 20) ||
        fseek(f, 0, SEEK_SET) != 0 || !(data = (char *)malloc((size_t)n + 1)))
    {
        fclose(f);
        return 0;
    }
    size = fread(data, 1, (size_t)n, f);
    fclose(f);
    if (size != (size_t)n)
    {
        free(data);
        return 0;
    }
    plen = strlen(prefix);
    while (pos < size)
    {
        const char *line = data + pos;
        const char *nl = (const char *)memchr(line, '\n', size - pos);
        size_t len = nl ? (size_t)(nl - line) + 1 : size - pos;
        size_t i = 0, k = 0;

        if (pos == 0 && len >= 3 && !memcmp(line, "\xEF\xBB\xBF", 3))
            i = 3;
        while (i < len && (line[i] == ' ' || line[i] == '\t'))
            i++;
        while (k < plen && i < len)
        {
            int c = line[i] == '-' ? '_' : tolower((unsigned char)line[i]);
            if (c != prefix[k])
                break;
            i++;
            k++;
        }
        if (k != plen || !memchr(line, '=', len))
            buf_add(&out, line, len);
        pos += len;
    }
    ok = !out.bad && replace_file(path, out.p ? out.p : "", out.len);
    free(out.p);
    free(data);
    return ok;
}

/* Full path in UTF-8 with '/' separators; lower case on Windows, where paths
 * are not case sensitive. The input is in the ANSI code page on Windows. */
static int normalise_path(const char *in, char *out, size_t size)
{
#ifdef _WIN32
    wchar_t w[2048], full[2048], longer[2048];
    wchar_t *use = full;
    DWORD n;
    char *p;

    /* UTF-8 (the libretro frontend, and the .exe with its manifest), else ANSI */
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in, -1, w, 2048) &&
        !MultiByteToWideChar(CP_ACP, 0, in, -1, w, 2048))
        return 0;
    n = GetFullPathNameW(w, 2048, full, NULL);
    if (!n || n >= 2048)
        return 0;
    n = GetLongPathNameW(full, longer, 2048);   /* undo 8.3 short names */
    if (n && n < 2048)
        use = longer;
    CharLowerW(use);
    if (!WideCharToMultiByte(CP_UTF8, 0, use, -1, out, (int)size, NULL, NULL))
        return 0;
    for (p = out; *p; p++)
        if (*p == '\\')
            *p = '/';
    n = (DWORD)strlen(out);
    while (n > 3 && out[n - 1] == '/')
        out[--n] = 0;
#else
    char full[PATH_MAX + 1];
    const char *use = realpath(in, full) ? full : in;
    size_t n = strlen(use);
    if (n >= size)
        return 0;
    memcpy(out, use, n + 1);
    while (n > 1 && out[n - 1] == '/')
        out[--n] = 0;
#endif
    /* one line per entry */
    return out[0] && !strpbrk(out, "\r\n");
}

int sc_key(const char *pak_path, const char *any_path, char *out, size_t size)
{
    unsigned char fp[KG_FINGERPRINT_LEN];

    if (!out || size < 80)
        return 0;
    if (pak_path && kg_fingerprint(pak_path, fp))
    {
        int i;
        strcpy(out, "fp:");
        for (i = 0; i < KG_FINGERPRINT_LEN; i++)
            snprintf(out + 3 + i * 2, 3, "%02x", fp[i]);
        return 1;
    }
    if (!any_path || !any_path[0])
        return 0;
    memcpy(out, "path:", 6);
    return normalise_path(any_path, out + 5, size - 5);
}

typedef struct
{
    int answer;
    char *key;
    char engine[SC_ENGINE_MAX];
} sc_entry;

static void free_entries(sc_entry *e, int n)
{
    int i;
    for (i = 0; i < n; i++)
        free(e[i].key);
    free(e);
}

/* letters, digits and '_' only, short enough; "" is allowed */
static int engine_ok(const char *s)
{
    size_t n = 0;
    for (; s[n]; n++)
        if (!((s[n] >= '0' && s[n] <= '9') || (s[n] >= 'a' && s[n] <= 'z') ||
              (s[n] >= 'A' && s[n] <= 'Z') || s[n] == '_' ||
              (s[n] == '-' && n && (!strcmp(s + n, "-LNS") || !strcmp(s + n, "-lns")))))
            return 0;
    return n < SC_ENGINE_MAX;
}

/* Reads every well formed "<answer> <engine>\t<key>" line; anything else is skipped.
 * A later line for the same key replaces an earlier one. */
static int load_entries(const char *file, sc_entry **out)
{
    FILE *f = fopen(file, "rb");
    sc_entry *e = NULL;
    int n = 0, cap = 0, c = 0;
    static char line[SC_LINE_MAX];

    *out = NULL;
    if (!f)
        return 0;
    while (c != EOF)
    {
        size_t len = 0;
        int bad = 0, a, i;
        char *tab, *key, *engine;

        while ((c = fgetc(f)) != EOF && c != '\n')
        {
            if (c == 0 || len + 1 >= sizeof(line))
                bad = 1;
            else
                line[len++] = (char)c;
        }
        if (bad || !len)
            continue;
        if (line[len - 1] == '\r')
            len--;
        line[len] = 0;
        tab = strchr(line, '\t');
        if (!tab)
            continue;
        *tab = 0;
        key = tab + 1;
        engine = strchr(line, ' ');
        if (engine)
            *engine++ = 0;
        else
            engine = tab;       /* "" */
        for (a = SC_YES; a <= SC_PENDING; a++)
            if (!strcmp(line, answer_names[a]))
                break;
        if (a > SC_PENDING || strlen(key) >= SC_KEY_MAX || !engine_ok(engine) ||
            ((a == SC_YES || a == SC_NO) && !engine[0]) ||
            (strncmp(key, "fp:", 3) && strncmp(key, "path:", 5)))
            continue;
        for (i = 0; i < n; i++)
            if (!strcmp(e[i].key, key))
                break;
        if (i == n)
        {
            if (n >= SC_MAX_ENTRIES)
                continue;
            if (n == cap)
            {
                sc_entry *ne = (sc_entry *)realloc(e, (size_t)(cap * 2 + 64) * sizeof(*e));
                if (!ne)
                    break;
                e = ne;
                cap = cap * 2 + 64;
            }
            e[n].key = (char *)malloc(strlen(key) + 1);
            if (!e[n].key)
                break;
            strcpy(e[n].key, key);
            n++;
        }
        e[i].answer = a;
        snprintf(e[i].engine, sizeof(e[i].engine), "%s", engine);
    }
    fclose(f);
    *out = e;
    return n;
}

int sc_store_get(const char *file, const char *key, char *engine, size_t size)
{
    sc_entry *e;
    int n, i, a = SC_NONE;

    if (engine && size)
        engine[0] = 0;
    if (!file || !file[0] || !key || !key[0])
        return SC_NONE;
    n = load_entries(file, &e);
    for (i = 0; i < n; i++)
        if (!strcmp(e[i].key, key))
        {
            a = e[i].answer;
            if (engine && size)
                snprintf(engine, size, "%s", e[i].engine);
        }
    free_entries(e, n);
    return a;
}

static void buf_entry(sc_buf *out, int answer, const char *engine, const char *key)
{
    buf_str(out, answer_names[answer]);
    if (engine[0])
    {
        buf_str(out, " ");
        buf_str(out, engine);
    }
    buf_str(out, "\t");
    buf_str(out, key);
    buf_str(out, "\n");
}

int sc_store_put(const char *file, const char *key, int answer, const char *engine)
{
    sc_entry *e;
    sc_buf out = { 0 };
    int n, i, ok;

    if (!engine)
        engine = "";
    if (!file || !file[0] || !key || !key[0] || answer < SC_NONE || answer > SC_PENDING ||
        !engine_ok(engine) || ((answer == SC_YES || answer == SC_NO) && !engine[0]))
        return 0;
    n = load_entries(file, &e);
    buf_str(&out, "# RomsetBOR save-state choices (F1 menu: Reset save-state choices)\n");
    for (i = 0; i < n; i++)
        if (strcmp(e[i].key, key))
            buf_entry(&out, e[i].answer, e[i].engine, e[i].key);
    if (answer != SC_NONE)
        buf_entry(&out, answer, engine, key);
    ok = !out.bad && replace_file(file, out.p, out.len);
    free(out.p);
    free_entries(e, n);
    return ok;
}

int sc_store_reset(const char *file)
{
    FILE *f;
    if (!file || !file[0])
        return 0;
    f = fopen(file, "rb");
    if (!f)
        return 1;
    fclose(f);
    return remove(file) == 0;
}

int sc_pick_alternative(const sc_candidate *c, int count, int primary,
                        int need_webm, int fab_only_build)
{
    int i, best = -1;

    for (i = 0; i < count; i++)
    {
        int d, bd;
        if (i == primary || !c[i].save_states || !c[i].analysed || c[i].fatal_risk ||
            c[i].unknown_count > SC_UNKNOWN_TOLERANCE || (need_webm && !c[i].webm) ||
            (fab_only_build && c[i].build != fab_only_build))
            continue;
        if (best < 0 || c[i].has_progress > c[best].has_progress)
        {
            best = i;
            continue;
        }
        if (c[i].has_progress < c[best].has_progress)
            continue;
        if (c[i].unknown_count < c[best].unknown_count)
        {
            best = i;
            continue;
        }
        if (c[i].unknown_count > c[best].unknown_count)
            continue;
        d = abs(c[i].build - c[primary].build);
        bd = abs(c[best].build - c[primary].build);
        if (d < bd || (d == bd && c[i].build > c[best].build))
            best = i;
    }
    return best;
}
