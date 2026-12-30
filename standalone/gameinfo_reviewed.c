/*
 * RomsetBOR - reviewed move names (see gameinfo_reviewed.h).
 *
 * Tab separated lines; "G" starts a game, the other lines belong to it:
 *   G  pak_sha256  title
 *   D  char  name  input  move_id                       delete
 *   S  char  name  input  move_id  to_char  to_char_name  to_model
 *      new_name  new_input  source  source_file  confidence   confirm/correct
 *   A  to_char  to_char_name  to_model  new_name  new_input
 *      source  source_file  confidence  move_id         add
 * A move is found by character id, name and input, because the doc:N ids
 * change between two reads; move_id only picks among identical entries. An
 * added entry takes its move_id when that is a free doc:N id (it may be empty).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gameinfo_reviewed.h"
#include "move_input.h"

#define RV_LINE_MAX 4096
#define RV_FILE_MAX (4L * 1024L * 1024L)
#define RV_FIELDS 13

typedef void (*rv_line_fn)(void *ctx, const char *line);

/* Well formed UTF-8 without control characters other than tab. */
static int rv_text_ok(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p)
    {
        int extra;
        if (*p < 0x80)
        {
            if ((*p < 0x20 && *p != '\t') || *p == 0x7F)
                return 0;
            p++;
            continue;
        }
        if (*p >= 0xC2 && *p <= 0xDF) extra = 1;
        else if (*p >= 0xE0 && *p <= 0xEF) extra = 2;
        else if (*p >= 0xF0 && *p <= 0xF4) extra = 3;
        else return 0;
        p++;
        while (extra--)
        {
            if ((*p & 0xC0) != 0x80)
                return 0;
            p++;
        }
    }
    return 1;
}

/* Calls fn for every line of the game `sha`, from one source of lines. */
typedef struct
{
    const char *sha;
    int active;
    rv_line_fn fn;
    void *ctx;
} rv_scan;

static void rv_feed(rv_scan *s, const char *line)
{
    if (line[0] == 'G' && line[1] == '\t')
    {
        size_t n = strlen(s->sha);
        s->active = !strncmp(line + 2, s->sha, n) &&
                    (line[2 + n] == '\t' || !line[2 + n]);
        return;
    }
    if (s->active && line[0] && line[0] != '#' && rv_text_ok(line))
        s->fn(s->ctx, line);
}

static void rv_each(const char *sha, const char *user_file, rv_line_fn fn, void *ctx)
{
    rv_scan s;
    char line[RV_LINE_MAX];
    FILE *f;
    size_t i;
    long total = 0;
    int first = 1;

    if (!sha || strlen(sha) != 64)
        return;
    s.sha = sha;
    s.fn = fn;
    s.ctx = ctx;
    s.active = 0;
    for (i = 0; i < gi_reviewed_line_count; i++)
        rv_feed(&s, gi_reviewed_lines[i]);

    f = (user_file && user_file[0]) ? fopen(user_file, "rb") : NULL;
    if (!f)
        return;
    s.active = 0;
    while (total < RV_FILE_MAX)
    {
        size_t n = 0;
        int c, too_long = 0;
        char *start = line;
        while ((c = fgetc(f)) != EOF && c != '\n' && total < RV_FILE_MAX)
        {
            total++;
            if (n + 1 < sizeof(line) && c)
                line[n++] = (char)c;
            else
                too_long = 1;       /* or a NUL byte: drop the line */
        }
        total++;
        while (n && line[n - 1] == '\r')
            n--;
        line[n] = 0;
        if (first && !strncmp(line, "\xEF\xBB\xBF", 3))
            start += 3;
        first = 0;
        if (!too_long)
            rv_feed(&s, start);
        else if (line[0] == 'G')
            s.active = 0;
        if (c == EOF)
            break;
    }
    fclose(f);
}

static void rv_hash_line(void *ctx, const char *line)
{
    unsigned long long *h = (unsigned long long *)ctx;
    const unsigned char *p = (const unsigned char *)line;
    if (!*h)
        *h = 1469598103934665603ULL;
    for (; *p; p++)
        *h = (*h ^ *p) * 1099511628211ULL;
    *h = (*h ^ '\n') * 1099511628211ULL;
}

unsigned long long gi_reviewed_hash(const char *sha, const char *user_file)
{
    unsigned long long h = 0;
    rv_each(sha, user_file, rv_hash_line, &h);
    return h;
}

/* ------------------------------------------------------------------------ */

typedef struct
{
    gi_info *info;
    int next_doc;       /* number for the next added doc:N entry */
    int changes;
} rv_apply;

typedef struct
{
    const char *cid, *cname, *model, *name, *input, *source, *file;
    double conf;
} rv_target;

static int rv_fits(const char *s, size_t cap) { return strlen(s) < cap; }

static void rv_set(char *dst, size_t cap, const char *src)
{
    snprintf(dst, cap, "%s", src);
}

/* Index of a character. Mods can have several with the same id (variants of
 * one fighter): "id" is the first of them, "id#1" the second, and so on. */
static int rv_find_char(const gi_info *info, const char *ref)
{
    const char *hash = strrchr(ref, '#');
    size_t len = hash ? (size_t)(hash - ref) : strlen(ref);
    long skip = hash ? strtol(hash + 1, NULL, 10) : 0;
    int i;
    for (i = 0; i < info->char_count; i++)
    {
        const char *id = info->characters[i].id;
        if (strlen(id) == len && !memcmp(id, ref, len) && skip-- <= 0)
            return i;
    }
    return -1;
}

/* Index of the character, creating it (before "general") when missing. */
static int rv_get_char(rv_apply *a, const rv_target *t)
{
    gi_info *info = a->info;
    gi_character *n;
    int i = rv_find_char(info, t->cid), at;

    if (i >= 0)
        return i;
    if (strchr(t->cid, '#'))
        return -1;                          /* that variant is not there */
    n = (gi_character *)realloc(info->characters,
                                (size_t)(info->char_count + 1) * sizeof(*n));
    if (!n)
        return -1;
    info->characters = n;
    at = info->char_count;
    if (strcmp(t->cid, "general") && rv_find_char(info, "general") >= 0)
        at = rv_find_char(info, "general");
    memmove(n + at + 1, n + at, (size_t)(info->char_count - at) * sizeof(*n));
    memset(n + at, 0, sizeof(*n));
    rv_set(n[at].id, sizeof(n[at].id), t->cid);
    rv_set(n[at].name, sizeof(n[at].name), t->cname);
    rv_set(n[at].model_path, sizeof(n[at].model_path), t->model);
    info->char_count++;
    a->changes++;
    return at;
}

static gi_move *rv_append(gi_character *ch)
{
    if (ch->move_count >= ch->move_cap)
    {
        int cap = ch->move_cap ? ch->move_cap * 2 : 16;
        gi_move *m = (gi_move *)realloc(ch->moves, (size_t)cap * sizeof(*m));
        if (!m)
            return NULL;
        ch->moves = m;
        ch->move_cap = cap;
    }
    memset(&ch->moves[ch->move_count], 0, sizeof(ch->moves[0]));
    return &ch->moves[ch->move_count++];
}

static int rv_matches(const gi_move *m, const char *name, const char *input)
{
    return m->has_name && !strcmp(m->name, name) && !strcmp(m->input, input);
}

static int rv_find_move(const gi_character *ch, const char *name, const char *input)
{
    int i;
    for (i = 0; i < ch->move_count; i++)
        if (rv_matches(&ch->moves[i], name, input))
            return i;
    return -1;
}

static void rv_remove_at(rv_apply *a, gi_character *ch, int i)
{
    memmove(ch->moves + i, ch->moves + i + 1,
            (size_t)(ch->move_count - i - 1) * sizeof(ch->moves[0]));
    ch->move_count--;
    a->changes++;
}

/* Removes every match except index `keep`; returns the new index of `keep`. */
static int rv_remove_matches(rv_apply *a, gi_character *ch, const char *name,
                             const char *input, int keep)
{
    int i;
    for (i = ch->move_count - 1; i >= 0; i--)
        if (i != keep && rv_matches(&ch->moves[i], name, input))
        {
            rv_remove_at(a, ch, i);
            if (i < keep)
                keep--;
        }
    return keep;
}

static void rv_checked(rv_apply *a, gi_move *m)
{
    if (m->needs_check)
    {
        m->needs_check = 0;
        a->changes++;
    }
}

static int rv_id_free(const gi_info *info, const char *id)
{
    int i, j;
    for (i = 0; i < info->char_count; i++)
        for (j = 0; j < info->characters[i].move_count; j++)
            if (!strcmp(info->characters[i].moves[j].id, id))
                return 0;
    return 1;
}

static void rv_add(rv_apply *a, gi_character *ch, const rv_target *t,
                   const char *id)
{
    int keep_id = !strncmp(id, "doc:", 4) && rv_fits(id, sizeof(((gi_move *)0)->id)) &&
                  rv_id_free(a->info, id);
    gi_move *m = rv_append(ch);
    if (!m)
        return;
    if (keep_id)
    {
        /* keep the counter above a kept doc:N, or a later new id repeats it */
        long v = strtol(id + 4, NULL, 10);
        rv_set(m->id, sizeof(m->id), id);
        if (v >= a->next_doc && v < 1000000000L)
            a->next_doc = (int)v + 1;
    }
    else
        snprintf(m->id, sizeof(m->id), "doc:%d", a->next_doc++);
    m->has_name = 1;
    rv_set(m->name, sizeof(m->name), t->name);
    rv_set(m->input, sizeof(m->input), t->input);
    mi_input_display(m->input, m->input_display, sizeof(m->input_display));
    if (m->input[0])
        mi_auto_label(m->id, m->input_display, m->auto_label, sizeof(m->auto_label));
    else
        rv_set(m->auto_label, sizeof(m->auto_label), t->name);
    rv_set(m->source, sizeof(m->source), t->source);
    rv_set(m->source_file, sizeof(m->source_file), t->file);
    m->confidence = t->conf;
    a->changes++;
}

static int rv_target_parse(char **f, rv_target *t)
{
    char *end = NULL;
    t->cid = f[0];
    t->cname = f[1];
    t->model = f[2];
    t->name = f[3];
    t->input = f[4];
    t->source = f[5];
    t->file = f[6];
    t->conf = strtod(f[7], &end);
    return t->cid[0] && t->name[0] && end != f[7] && !*end &&
           t->conf >= 0.0 && t->conf <= 1.0 &&
           rv_fits(t->cid, sizeof(((gi_character *)0)->id)) &&
           rv_fits(t->cname, sizeof(((gi_character *)0)->name)) &&
           rv_fits(t->model, sizeof(((gi_character *)0)->model_path)) &&
           rv_fits(t->name, sizeof(((gi_move *)0)->name)) &&
           rv_fits(t->input, sizeof(((gi_move *)0)->input)) &&
           rv_fits(t->source, sizeof(((gi_move *)0)->source)) &&
           rv_fits(t->file, sizeof(((gi_move *)0)->source_file));
}

static void rv_confirm_or_correct(rv_apply *a, char **f, const rv_target *t)
{
    const char *cid = f[1], *name = f[2], *input = f[3], *id = f[4];
    int ti = rv_get_char(a, t);             /* may move the character array */
    int ci = rv_find_char(a->info, cid);
    int same = !strcmp(cid, t->cid) && !strcmp(name, t->name) &&
               !strcmp(input, t->input);
    gi_character *to, *from;
    gi_move *m;
    int first, existing, i;

    if (ti < 0)
        return;
    to = &a->info->characters[ti];
    from = ci >= 0 ? &a->info->characters[ci] : NULL;
    existing = rv_find_move(to, t->name, t->input);
    first = from ? rv_find_move(from, name, input) : -1;
    if (first < 0)
    {
        /* this read did not produce the old entry */
        if (existing >= 0)
            rv_checked(a, &to->moves[existing]);
        else
            rv_add(a, to, t, "");
        return;
    }
    for (i = first; i < from->move_count; i++)
        if (rv_matches(&from->moves[i], name, input) && !strcmp(from->moves[i].id, id))
        {
            first = i;
            break;
        }
    if (!same && existing >= 0)
    {
        /* the corrected entry is already there: the old one is a duplicate */
        rv_checked(a, &to->moves[existing]);
        rv_remove_matches(a, from, name, input, -1);
        return;
    }
    first = rv_remove_matches(a, from, name, input, first);
    m = &from->moves[first];
    if (strcmp(m->input, t->input))
    {
        rv_set(m->input, sizeof(m->input), t->input);
        mi_input_display(m->input, m->input_display, sizeof(m->input_display));
        if (m->input[0])
            mi_auto_label(m->id, m->input_display, m->auto_label, sizeof(m->auto_label));
        else
            rv_set(m->auto_label, sizeof(m->auto_label), t->name);
        a->changes++;
    }
    else if (!m->input[0] && strcmp(m->name, t->name))
        rv_set(m->auto_label, sizeof(m->auto_label), t->name);
    if (strcmp(m->name, t->name))
    {
        rv_set(m->name, sizeof(m->name), t->name);
        a->changes++;
    }
    rv_checked(a, m);
    if (from != to)
    {
        gi_move copy = *m;
        gi_move *dst = rv_append(to);
        if (!dst)
            return;
        *dst = copy;
        rv_remove_at(a, from, first);
    }
}

static void rv_apply_line(void *ctx, const char *line)
{
    rv_apply *a = (rv_apply *)ctx;
    char buf[RV_LINE_MAX], *f[RV_FIELDS], *p;
    rv_target t;
    int n = 0;

    if (strlen(line) >= sizeof(buf))
        return;
    strcpy(buf, line);
    for (p = buf;;)
    {
        if (n == RV_FIELDS)
            return;                         /* too many fields */
        f[n++] = p;
        p = strchr(p, '\t');
        if (!p)
            break;
        *p++ = 0;
    }
    if (!strcmp(f[0], "D") && n == 5)
    {
        int ci = rv_find_char(a->info, f[1]);
        if (ci >= 0)
            rv_remove_matches(a, &a->info->characters[ci], f[2], f[3], -1);
    }
    else if (!strcmp(f[0], "S") && n == 13)
    {
        if (rv_target_parse(f + 5, &t))
            rv_confirm_or_correct(a, f, &t);
    }
    else if (!strcmp(f[0], "A") && n == 10)
    {
        if (rv_target_parse(f + 1, &t))
        {
            int ti = rv_get_char(a, &t), i;
            gi_character *ch;
            if (ti < 0)
                return;
            ch = &a->info->characters[ti];
            i = rv_find_move(ch, t.name, t.input);
            if (i >= 0)
                rv_checked(a, &ch->moves[i]);
            else
                rv_add(a, ch, &t, f[9]);
        }
    }
}

int gi_reviewed_apply(gi_info *info, const char *sha, const char *user_file)
{
    rv_apply a;
    int i, j;

    if (!info)
        return 0;
    a.info = info;
    a.changes = 0;
    a.next_doc = 1;
    for (i = 0; i < info->char_count; i++)
        for (j = 0; j < info->characters[i].move_count; j++)
        {
            const char *id = info->characters[i].moves[j].id;
            if (!strncmp(id, "doc:", 4))
            {
                long v = strtol(id + 4, NULL, 10);
                if (v >= a.next_doc && v < 1000000000L)
                    a.next_doc = (int)v + 1;
            }
        }
    rv_each(sha, user_file, rv_apply_line, &a);
    return a.changes;
}
