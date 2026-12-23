/*
 * RomsetBOR - game info JSON reader / user override applier.
 *
 * Reads the info.json schema v1 produced by `romsetbor --extract-info` and
 * the optional read-only <cache_key>.user.json written by Romset Studio.
 * Also used by the standalone F1 move-list page and by macro label lookup.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <sys/stat.h>

#include "gameinfo.h"
#include "move_input.h"
#include "ob_json.h"

#ifdef _WIN32
#define GI_STAT _stat64
typedef struct _stat64 gi_stat_t;
#else
#define GI_STAT stat
typedef struct stat gi_stat_t;
#endif

static int gi_is_dir(const char *path)
{
    gi_stat_t st;
    if (!path || !path[0])
        return 0;
    return GI_STAT(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int gi_is_file(const char *path)
{
    gi_stat_t st;
    if (!path || !path[0])
        return 0;
    return GI_STAT(path, &st) == 0 && (st.st_mode & S_IFMT) != S_IFDIR;
}

static void gi_ci_copy(char *dst, size_t cap, const char *src)
{
    if (!dst || !cap)
        return;
    if (!src)
        src = "";
    snprintf(dst, cap, "%s", src);
}

void gi_slugify(const char *key, char *out, size_t cap)
{
    size_t used = 0;
    int pending_dash = 0;
    const char *p;

    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (!key)
        return;
    for (p = key; *p; p++)
    {
        unsigned char c = (unsigned char)*p;
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
        {
            if (pending_dash && used > 0 && used + 1 < cap)
                out[used++] = '-';
            pending_dash = 0;
            if (used + 1 < cap)
                out[used++] = (char)c;
        }
        else
        {
            pending_dash = used > 0;
        }
    }
    out[used] = 0;
}

void gi_info_init(gi_info *info)
{
    if (info)
        memset(info, 0, sizeof(*info));
}

void gi_info_free(gi_info *info)
{
    int i;
    if (!info)
        return;
    for (i = 0; i < info->char_count; i++)
        free(info->characters[i].moves);
    free(info->characters);
    free(info->controls);
    free(info->images);
    free(info->notes);
    memset(info, 0, sizeof(*info));
}

/* ------------------------------------------------------------------------ */
/* Minimal JSON DOM parser                                                  */
/* ------------------------------------------------------------------------ */

enum { GI_MJ_NULL, GI_MJ_BOOL, GI_MJ_NUM, GI_MJ_STR, GI_MJ_ARR, GI_MJ_OBJ };

typedef struct gi_mj
{
    int type;
    double num;
    int boolean;
    char *str;
    struct gi_mj **items;
    char **keys;
    int count;
    int cap;
} gi_mj;

typedef struct
{
    const char *p;
    int error;
    int depth;
    int nodes;
    int raw_bytes;          /* \\u0080-\\u00ff is one byte, not UTF-8 */
} gi_mj_parser;

static void gi_mj_free(gi_mj *v)
{
    int i;
    if (!v)
        return;
    if (v->type == GI_MJ_ARR || v->type == GI_MJ_OBJ)
    {
        for (i = 0; i < v->count; i++)
        {
            if (v->keys && v->keys[i])
                free(v->keys[i]);
            if (v->items && v->items[i])
                gi_mj_free(v->items[i]);
        }
        free(v->keys);
        free(v->items);
    }
    free(v->str);
    free(v);
}

static gi_mj *gi_mj_new(int type)
{
    gi_mj *v = (gi_mj *)calloc(1, sizeof(gi_mj));
    if (v)
        v->type = type;
    return v;
}

static void gi_mj_skip_ws(gi_mj_parser *ps)
{
    while (ps->p && *ps->p && isspace((unsigned char)*ps->p))
        ps->p++;
}

static int gi_mj_push(gi_mj *parent, char *key, gi_mj *item)
{
    if (!parent || !item)
        return 0;
    if (parent->count >= parent->cap)
    {
        int ncap = parent->cap ? parent->cap * 2 : 8;
        gi_mj **ni = (gi_mj **)realloc(parent->items, (size_t)ncap * sizeof(*ni));
        if (!ni)
            return 0;
        parent->items = ni;
        if (parent->type == GI_MJ_OBJ)
        {
            char **nk = (char **)realloc(parent->keys, (size_t)ncap * sizeof(*nk));
            if (!nk)
                return 0;
            parent->keys = nk;
        }
        parent->cap = ncap;
    }
    parent->items[parent->count] = item;
    if (parent->type == GI_MJ_OBJ)
        parent->keys[parent->count] = key;
    parent->count++;
    return 1;
}

static int gi_mj_hex(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t gi_mj_utf8(char *out, size_t cap, size_t used, unsigned int cp)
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

static char *gi_mj_parse_string(gi_mj_parser *ps)
{
    size_t cap = 256, used = 0;
    char *out;
    if (!ps->p || *ps->p != '"')
    {
        ps->error = 1;
        return NULL;
    }
    ps->p++;
    out = (char *)malloc(cap);
    if (!out)
    {
        ps->error = 1;
        return NULL;
    }
    while (*ps->p && *ps->p != '"')
    {
        unsigned char c = (unsigned char)*ps->p++;
        if (c < 0x20)
        {
            ps->error = 1;      /* raw control character (escaped ones are fine) */
            break;
        }
        if (c == '\\')
        {
            char e = *ps->p++;
            if (!e) { ps->error = 1; break; }
            if (e == '"' || e == '\\' || e == '/') c = (unsigned char)e;
            else if (e == 'b') c = '\b';
            else if (e == 'f') c = '\f';
            else if (e == 'n') c = '\n';
            else if (e == 'r') c = '\r';
            else if (e == 't') c = '\t';
            else if (e == 'u')
            {
                int i;
                unsigned int cp = 0;
                for (i = 0; i < 4; i++)
                {
                    int h = gi_mj_hex((unsigned char)*ps->p);
                    if (h < 0) { ps->error = 1; break; }
                    ps->p++;
                    cp = (cp << 4) | (unsigned int)h;
                }
                if (ps->error)
                    break;
                if (used + 8 >= cap)
                {
                    char *n = (char *)realloc(out, cap * 2);
                    if (!n) { ps->error = 1; break; }
                    out = n; cap *= 2;
                }
                if (ps->raw_bytes && cp >= 0x80 && cp <= 0xFF)
                    out[used++] = (char)cp;     /* room checked above */
                else
                    used = gi_mj_utf8(out, cap, used, cp);
                continue;
            }
            else
            {
                ps->error = 1;
                break;
            }
        }
        if (used + 8 >= cap)
        {
            char *n = (char *)realloc(out, cap * 2);
            if (!n) { ps->error = 1; break; }
            out = n; cap *= 2;
        }
        out[used++] = (char)c;
    }
    if (ps->error || *ps->p != '"')
    {
        free(out);
        ps->error = 1;
        return NULL;
    }
    ps->p++;
    out[used] = 0;
    return out;
}

static gi_mj *gi_mj_parse_value(gi_mj_parser *ps);

static gi_mj *gi_mj_parse_array(gi_mj_parser *ps)
{
    gi_mj *arr = gi_mj_new(GI_MJ_ARR);
    if (!arr) { ps->error = 1; return NULL; }
    ps->p++;
    gi_mj_skip_ws(ps);
    if (*ps->p == ']') { ps->p++; return arr; }
    for (;;)
    {
        gi_mj *item;
        gi_mj_skip_ws(ps);
        item = gi_mj_parse_value(ps);
        if (!item || !gi_mj_push(arr, NULL, item))
        {
            gi_mj_free(item);
            ps->error = 1;
            break;
        }
        gi_mj_skip_ws(ps);
        if (*ps->p == ',') { ps->p++; continue; }
        if (*ps->p == ']') { ps->p++; break; }
        ps->error = 1;
        break;
    }
    if (ps->error)
    {
        gi_mj_free(arr);
        return NULL;
    }
    return arr;
}

static gi_mj *gi_mj_parse_object(gi_mj_parser *ps)
{
    gi_mj *obj = gi_mj_new(GI_MJ_OBJ);
    if (!obj) { ps->error = 1; return NULL; }
    ps->p++;
    gi_mj_skip_ws(ps);
    if (*ps->p == '}') { ps->p++; return obj; }
    for (;;)
    {
        char *key;
        gi_mj *val;
        gi_mj_skip_ws(ps);
        key = gi_mj_parse_string(ps);
        if (!key) { ps->error = 1; break; }
        gi_mj_skip_ws(ps);
        if (*ps->p != ':') { free(key); ps->error = 1; break; }
        ps->p++;
        gi_mj_skip_ws(ps);
        val = gi_mj_parse_value(ps);
        if (!val || !gi_mj_push(obj, key, val))
        {
            free(key);
            gi_mj_free(val);
            ps->error = 1;
            break;
        }
        gi_mj_skip_ws(ps);
        if (*ps->p == ',') { ps->p++; continue; }
        if (*ps->p == '}') { ps->p++; break; }
        ps->error = 1;
        break;
    }
    if (ps->error)
    {
        gi_mj_free(obj);
        return NULL;
    }
    return obj;
}

static gi_mj *gi_mj_parse_number(gi_mj_parser *ps)
{
    const char *start = ps->p;
    char *end = NULL;
    gi_mj *v = gi_mj_new(GI_MJ_NUM);
    if (!v) { ps->error = 1; return NULL; }
    if (*ps->p == '-') ps->p++;
    if (!isdigit((unsigned char)*ps->p)) { ps->error = 1; gi_mj_free(v); return NULL; }
    while (isdigit((unsigned char)*ps->p)) ps->p++;
    if (*ps->p == '.')
    {
        ps->p++;
        while (isdigit((unsigned char)*ps->p)) ps->p++;
    }
    if (*ps->p == 'e' || *ps->p == 'E')
    {
        ps->p++;
        if (*ps->p == '+' || *ps->p == '-') ps->p++;
        while (isdigit((unsigned char)*ps->p)) ps->p++;
    }
    v->num = strtod(start, &end);
    if (end == start) { ps->error = 1; gi_mj_free(v); return NULL; }
    return v;
}

static gi_mj *gi_mj_parse_value(gi_mj_parser *ps)
{
    gi_mj *v = NULL;
    gi_mj_skip_ws(ps);
    if (++ps->nodes > 200000 || ++ps->depth > 48)
    {
        ps->error = 1;
        ps->depth--;
        return NULL;
    }
    switch (*ps->p)
    {
    case '"':
        v = gi_mj_new(GI_MJ_STR);
        if (v) v->str = gi_mj_parse_string(ps);
        if (v && !v->str) { gi_mj_free(v); v = NULL; }
        break;
    case '[':
        v = gi_mj_parse_array(ps);
        break;
    case '{':
        v = gi_mj_parse_object(ps);
        break;
    case 't':
        if (strncmp(ps->p, "true", 4) == 0)
        {
            ps->p += 4;
            v = gi_mj_new(GI_MJ_BOOL);
            if (v) v->boolean = 1;
        }
        else ps->error = 1;
        break;
    case 'f':
        if (strncmp(ps->p, "false", 5) == 0)
        {
            ps->p += 5;
            v = gi_mj_new(GI_MJ_BOOL);
        }
        else ps->error = 1;
        break;
    case 'n':
        if (strncmp(ps->p, "null", 4) == 0)
        {
            ps->p += 4;
            v = gi_mj_new(GI_MJ_NULL);
        }
        else ps->error = 1;
        break;
    default:
        if (*ps->p == '-' || isdigit((unsigned char)*ps->p))
            v = gi_mj_parse_number(ps);
        else
            ps->error = 1;
        break;
    }
    ps->depth--;
    if (ps->error)
    {
        gi_mj_free(v);
        return NULL;
    }
    return v;
}

static gi_mj *gi_mj_parse(const char *text, int raw_bytes)
{
    gi_mj_parser ps;
    gi_mj *root;
    memset(&ps, 0, sizeof(ps));
    ps.p = text;
    ps.raw_bytes = raw_bytes;
    if (!text)
        return NULL;
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        ps.p += 3;
    root = gi_mj_parse_value(&ps);
    if (!root || ps.error)
    {
        gi_mj_free(root);
        return NULL;
    }
    return root;
}

static gi_mj *gi_mj_get(gi_mj *obj, const char *key)
{
    int i;
    if (!obj || obj->type != GI_MJ_OBJ || !key)
        return NULL;
    for (i = 0; i < obj->count; i++)
        if (obj->keys && obj->keys[i] && strcmp(obj->keys[i], key) == 0)
            return obj->items[i];
    return NULL;
}

static gi_mj *gi_mj_get_ci(gi_mj *obj, const char *key)
{
    int i;
    if (!obj || obj->type != GI_MJ_OBJ || !key)
        return NULL;
    for (i = 0; i < obj->count; i++)
        if (obj->keys && obj->keys[i] && strcasecmp(obj->keys[i], key) == 0)
            return obj->items[i];
    return NULL;
}

static const char *gi_mj_str(gi_mj *v)
{
    if (!v || v->type != GI_MJ_STR || !v->str)
        return "";
    return v->str;
}

static void gi_mj_copy_str(gi_mj *obj, const char *key, char *out, size_t cap)
{
    gi_mj *v = gi_mj_get(obj, key);
    if (!v)
        v = gi_mj_get_ci(obj, key);
    if (out && cap)
        gi_ci_copy(out, cap, gi_mj_str(v));
}

static char *gi_read_file(const char *path, size_t *size_out)
{
    FILE *f;
    long size;
    char *buf;
    if (size_out) *size_out = 0;
    if (!path || !path[0])
        return NULL;
    f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0)
    {
        fclose(f);
        return NULL;
    }
    rewind(f);
    if (size > 64 * 1024 * 1024)
    {
        fclose(f);
        return NULL;
    }
    buf = (char *)malloc((size_t)size + 1);
    if (!buf)
    {
        fclose(f);
        return NULL;
    }
    if (size > 0 && fread(buf, 1, (size_t)size, f) != (size_t)size)
    {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[size] = 0;
    fclose(f);
    if (size_out) *size_out = (size_t)size;
    return buf;
}

/* ------------------------------------------------------------------------ */
/* info.json -> gi_info                                                     */
/* ------------------------------------------------------------------------ */

static gi_character *gi_add_character(gi_info *info)
{
    gi_character *n = (gi_character *)realloc(info->characters,
                                             (size_t)(info->char_count + 1) * sizeof(*n));
    if (!n)
        return NULL;
    info->characters = n;
    memset(&info->characters[info->char_count], 0, sizeof(info->characters[0]));
    return &info->characters[info->char_count++];
}

static gi_move *gi_add_move(gi_character *ch)
{
    gi_move *n;
    if (ch->move_count >= ch->move_cap)
    {
        int nc = ch->move_cap ? ch->move_cap * 2 : 16;
        n = (gi_move *)realloc(ch->moves, (size_t)nc * sizeof(*n));
        if (!n)
            return NULL;
        ch->moves = n;
        ch->move_cap = nc;
    }
    memset(&ch->moves[ch->move_count], 0, sizeof(ch->moves[0]));
    return &ch->moves[ch->move_count++];
}

static void gi_parse_info_root(gi_mj *root, gi_info *info)
{
    gi_mj *v;
    int i, j;

    if (!root || root->type != GI_MJ_OBJ)
        return;
    v = gi_mj_get(root, "schema");
    if (v && v->type == GI_MJ_NUM)
        info->schema = (int)v->num;
    else
        info->schema = 1;
    gi_mj_copy_str(root, "game", info->game, sizeof(info->game));
    gi_mj_copy_str(root, "pak_sha256", info->pak_sha256, sizeof(info->pak_sha256));
    gi_mj_copy_str(root, "generated", info->generated, sizeof(info->generated));
    gi_mj_copy_str(root, "description", info->description, sizeof(info->description));

    v = gi_mj_get(root, "controls");
    if (v && v->type == GI_MJ_ARR && v->count > 0)
    {
        info->controls = (gi_control *)calloc((size_t)v->count, sizeof(gi_control));
        if (info->controls)
        {
            for (i = 0; i < v->count; i++)
            {
                gi_mj *o = v->items[i];
                if (!o || o->type != GI_MJ_OBJ)
                    continue;
                gi_mj_copy_str(o, "button", info->controls[info->control_count].button,
                               sizeof(info->controls[0].button));
                gi_mj_copy_str(o, "action", info->controls[info->control_count].action,
                               sizeof(info->controls[0].action));
                if (info->controls[info->control_count].button[0] ||
                    info->controls[info->control_count].action[0])
                    info->control_count++;
            }
        }
    }

    v = gi_mj_get(root, "characters");
    if (v && v->type == GI_MJ_ARR)
    {
        for (i = 0; i < v->count; i++)
        {
            gi_mj *co = v->items[i];
            gi_character *ch;
            gi_mj *mv;
            if (!co || co->type != GI_MJ_OBJ)
                continue;
            ch = gi_add_character(info);
            if (!ch)
                break;
            gi_mj_copy_str(co, "id", ch->id, sizeof(ch->id));
            gi_mj_copy_str(co, "name", ch->name, sizeof(ch->name));
            gi_mj_copy_str(co, "model_path", ch->model_path, sizeof(ch->model_path));
            mv = gi_mj_get(co, "moves");
            if (mv && mv->type == GI_MJ_ARR)
            {
                for (j = 0; j < mv->count; j++)
                {
                    gi_mj *mo = mv->items[j];
                    gi_move *m;
                    gi_mj *nv, *cv;
                    if (!mo || mo->type != GI_MJ_OBJ)
                        continue;
                    m = gi_add_move(ch);
                    if (!m)
                        break;
                    gi_mj_copy_str(mo, "id", m->id, sizeof(m->id));
                    nv = gi_mj_get(mo, "name");
                    if (nv && nv->type == GI_MJ_STR && nv->str && nv->str[0])
                    {
                        m->has_name = 1;
                        gi_ci_copy(m->name, sizeof(m->name), nv->str);
                    }
                    gi_mj_copy_str(mo, "auto_label", m->auto_label, sizeof(m->auto_label));
                    gi_mj_copy_str(mo, "input", m->input, sizeof(m->input));
                    gi_mj_copy_str(mo, "input_display", m->input_display, sizeof(m->input_display));
                    gi_mj_copy_str(mo, "source", m->source, sizeof(m->source));
                    gi_mj_copy_str(mo, "source_file", m->source_file, sizeof(m->source_file));
                    cv = gi_mj_get(mo, "confidence");
                    if (cv && cv->type == GI_MJ_NUM)
                        m->confidence = cv->num;
                    cv = gi_mj_get(mo, "needs_check");
                    if (cv)
                        m->needs_check = cv->type == GI_MJ_BOOL ? cv->boolean :
                                         (cv->type == GI_MJ_NUM ? cv->num != 0 : 0);
                }
            }
        }
    }

    v = gi_mj_get(root, "images");
    if (v && v->type == GI_MJ_ARR && v->count > 0)
    {
        info->images = (gi_image *)calloc((size_t)v->count, sizeof(gi_image));
        if (info->images)
        {
            for (i = 0; i < v->count; i++)
            {
                gi_mj *o = v->items[i];
                if (!o || o->type != GI_MJ_OBJ)
                    continue;
                gi_mj_copy_str(o, "file", info->images[info->image_count].file,
                               sizeof(info->images[0].file));
                gi_mj_copy_str(o, "kind", info->images[info->image_count].kind,
                               sizeof(info->images[0].kind));
                if (info->images[info->image_count].file[0])
                    info->image_count++;
            }
        }
    }

    v = gi_mj_get(root, "notes");
    if (v && v->type == GI_MJ_ARR && v->count > 0)
    {
        info->notes = (gi_note *)calloc((size_t)v->count, sizeof(gi_note));
        if (info->notes)
        {
            for (i = 0; i < v->count; i++)
            {
                gi_mj *o = v->items[i];
                if (!o || o->type != GI_MJ_OBJ)
                    continue;
                gi_mj_copy_str(o, "file", info->notes[info->note_count].file,
                               sizeof(info->notes[0].file));
                gi_mj_copy_str(o, "lang", info->notes[info->note_count].lang,
                               sizeof(info->notes[0].lang));
                gi_mj_copy_str(o, "excerpt", info->notes[info->note_count].excerpt,
                               sizeof(info->notes[0].excerpt));
                if (info->notes[info->note_count].file[0])
                    info->note_count++;
            }
        }
    }
}

static int gi_norm_key(const char *s, char *out, size_t cap)
{
    size_t used = 0;
    if (!s || !out || !cap)
        return 0;
    for (; *s && used + 1 < cap; s++)
    {
        unsigned char c = (unsigned char)*s;
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out[used++] = (char)c;
    }
    out[used] = 0;
    return used > 0;
}

static void gi_model_alias(const char *path, char *out, size_t cap)
{
    const char *base = path, *p, *dot;
    size_t n;
    if (!out || cap == 0)
        return;
    out[0] = 0;
    for (p = path ? path : ""; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    dot = strrchr(base, '.');
    n = dot && dot != base ? (size_t)(dot - base) : strlen(base);
    if (n >= cap)
        n = cap - 1;
    memcpy(out, base, n);
    out[n] = 0;
}

int gi_find_character(const gi_info *info, const char *key)
{
    int i;
    char nk[128], ck[128], alias[256];
    if (!info || !key || !key[0])
        return -1;
    for (i = 0; i < info->char_count; i++)
    {
        if (!strcasecmp(info->characters[i].id, key) ||
            !strcasecmp(info->characters[i].name, key))
            return i;
    }
    {
        char raw[256];
        if (ob_json_latin1_bytes(key, raw, sizeof(raw)))
            return gi_find_character(info, raw);
    }
    if (!gi_norm_key(key, nk, sizeof(nk)))
        return -1;
    for (i = 0; i < info->char_count; i++)
    {
        if (gi_norm_key(info->characters[i].id, ck, sizeof(ck)) && !strcmp(ck, nk))
            return i;
        if (gi_norm_key(info->characters[i].name, ck, sizeof(ck)) && !strcmp(ck, nk))
            return i;
        gi_model_alias(info->characters[i].model_path, alias, sizeof(alias));
        if (gi_norm_key(alias, ck, sizeof(ck)) && !strcmp(ck, nk))
            return i;
    }
    return -1;
}

int gi_find_move(const gi_character *ch, const char *move_id)
{
    int i;
    if (!ch || !move_id)
        return -1;
    for (i = 0; i < ch->move_count; i++)
        if (!strcasecmp(ch->moves[i].id, move_id))
            return i;
    {
        char raw[256];
        if (ob_json_latin1_bytes(move_id, raw, sizeof(raw)))
            return gi_find_move(ch, raw);
    }
    return -1;
}

static void gi_apply_move_fields(gi_info *info, const char *char_key,
                                 const char *move_key, gi_mj *mo)
{
    int ci, mi;
    gi_move *m;
    gi_mj *v;

    if (!info || !char_key || !move_key || !mo || mo->type != GI_MJ_OBJ)
        return;
    ci = gi_find_character(info, char_key);
    if (ci < 0)
        return;
    mi = gi_find_move(&info->characters[ci], move_key);
    if (mi < 0)
        return;
    m = &info->characters[ci].moves[mi];
    v = gi_mj_get_ci(mo, "name");
    if (v && v->type == GI_MJ_STR && v->str && v->str[0])
    {
        m->has_name = 1;
        gi_ci_copy(m->name, sizeof(m->name), v->str);
    }
    v = gi_mj_get_ci(mo, "input");
    if (v && v->type == GI_MJ_STR && v->str && v->str[0])
    {
        char canon[128];
        if (mi_normalize_input(v->str, canon, sizeof(canon)))
            gi_ci_copy(m->input, sizeof(m->input), canon);
        else
            gi_ci_copy(m->input, sizeof(m->input), v->str);
        mi_input_display(m->input, m->input_display, sizeof(m->input_display));
    }
}

static void gi_apply_moves_container(gi_info *info, gi_mj *moves)
{
    int i, j;
    if (!moves || moves->type != GI_MJ_OBJ)
        return;
    for (i = 0; i < moves->count; i++)
    {
        const char *key = moves->keys[i];
        gi_mj *val = moves->items[i];
        const char *sep;
        if (!key || !val)
            continue;
        if (val->type != GI_MJ_OBJ)
            continue;
        if ((sep = strchr(key, '/')) != NULL || (sep = strchr(key, ':')) != NULL)
        {
            char ck[128];
            size_t n = (size_t)(sep - key);
            if (n >= sizeof(ck)) n = sizeof(ck) - 1;
            memcpy(ck, key, n);
            ck[n] = 0;
            gi_apply_move_fields(info, ck, sep + 1, val);
        }
        else if (gi_mj_get_ci(val, "name") || gi_mj_get_ci(val, "input"))
        {
            /* "moves": {"char": {"name": ...}} without move id: skip */
        }
        else
        {
            for (j = 0; j < val->count; j++)
                gi_apply_move_fields(info, key, val->keys[j], val->items[j]);
        }
    }
}

void gi_apply_user_json(gi_info *info, const char *path)
{
    char *text;
    gi_mj *root;
    gi_mj *chars, *moves;
    int i;

    if (!info || !path || !path[0] || !gi_is_file(path))
        return;
    text = gi_read_file(path, NULL);
    if (!text)
        return;
    root = gi_mj_parse(text, 0);
    free(text);
    if (!root)
        return;

    chars = gi_mj_get(root, "characters");
    if (chars && chars->type == GI_MJ_OBJ)
    {
        for (i = 0; i < chars->count; i++)
        {
            const char *key = chars->keys[i];
            gi_mj *co = chars->items[i];
            int ci;
            if (!key || !co || co->type != GI_MJ_OBJ)
                continue;
            ci = gi_find_character(info, key);
            if (ci < 0)
                continue;
            {
                gi_mj *nv = gi_mj_get_ci(co, "name");
                if (nv && nv->type == GI_MJ_STR && nv->str && nv->str[0])
                    gi_ci_copy(info->characters[ci].name,
                               sizeof(info->characters[ci].name), nv->str);
                gi_apply_moves_container(info, gi_mj_get_ci(co, "moves"));
            }
        }
    }
    else if (chars && chars->type == GI_MJ_ARR)
    {
        for (i = 0; i < chars->count; i++)
        {
            gi_mj *co = chars->items[i];
            const char *key;
            int ci;
            if (!co || co->type != GI_MJ_OBJ)
                continue;
            key = gi_mj_str(gi_mj_get_ci(co, "id"));
            if (!key[0])
                key = gi_mj_str(gi_mj_get_ci(co, "character"));
            if (!key[0])
                continue;
            ci = gi_find_character(info, key);
            if (ci < 0)
                continue;
            {
                gi_mj *nv = gi_mj_get_ci(co, "name");
                if (nv && nv->type == GI_MJ_STR && nv->str && nv->str[0])
                    gi_ci_copy(info->characters[ci].name,
                               sizeof(info->characters[ci].name), nv->str);
                gi_apply_moves_container(info, gi_mj_get_ci(co, "moves"));
            }
        }
    }

    moves = gi_mj_get(root, "moves");
    if (moves && moves->type == GI_MJ_OBJ)
    {
        gi_apply_moves_container(info, moves);
    }
    else if (moves && moves->type == GI_MJ_ARR)
    {
        for (i = 0; i < moves->count; i++)
        {
            gi_mj *mo = moves->items[i];
            const char *ck, *mk;
            if (!mo || mo->type != GI_MJ_OBJ)
                continue;
            ck = gi_mj_str(gi_mj_get_ci(mo, "character"));
            if (!ck[0])
                ck = gi_mj_str(gi_mj_get_ci(mo, "char"));
            mk = gi_mj_str(gi_mj_get_ci(mo, "id"));
            if (!mk[0])
                mk = gi_mj_str(gi_mj_get_ci(mo, "move"));
            if (!mk[0])
                mk = gi_mj_str(gi_mj_get_ci(mo, "moveid"));
            gi_apply_move_fields(info, ck, mk, mo);
        }
    }
    gi_mj_free(root);
}

int gi_load_files(const char *info_path, const char *user_path, gi_info *info)
{
    char *text;
    gi_mj *root;
    if (!info)
        return 0;
    gi_info_init(info);
    text = gi_read_file(info_path, NULL);
    if (!text)
        return 0;
    root = gi_mj_parse(text, 1);
    free(text);
    if (!root)
        return 0;
    gi_parse_info_root(root, info);
    gi_mj_free(root);
    if (user_path && user_path[0])
        gi_apply_user_json(info, user_path);
    return info->schema == 1 || info->game[0] || info->char_count > 0;
}

int gi_load(const char *dir, const char *cache_key, gi_info *info)
{
    char info_path[2048], user_path[2048];
    if (info)
        gi_info_init(info);
    if (!dir || !dir[0] || !cache_key || !cache_key[0])
        return 0;
    snprintf(info_path, sizeof(info_path), "%s/%s.info.json", dir, cache_key);
    snprintf(user_path, sizeof(user_path), "%s/%s.user.json", dir, cache_key);
    return gi_load_files(info_path, user_path, info);
}

int gi_find_info_dir(const char *explicit_dir, const char *exe_dir,
                     char *out, size_t cap)
{
    const char *env;
    const char *cands[12];
    char buf[8][2048];
    int i;

    if (!out || cap == 0)
        return 0;
    out[0] = 0;
    if (explicit_dir && explicit_dir[0])
    {
        snprintf(out, cap, "%s", explicit_dir);
        return 1;
    }
    env = getenv("ROMSETBOR_GAMEINFO_DIR");
    if (env && env[0] && gi_is_dir(env))
    {
        snprintf(out, cap, "%s", env);
        return 1;
    }
    for (i = 0; i < 8; i++)
        buf[i][0] = 0;
    if (exe_dir && exe_dir[0])
    {
        snprintf(buf[0], sizeof(buf[0]), "%s/../../gameinfo", exe_dir);
        snprintf(buf[1], sizeof(buf[1]), "%s/../gameinfo", exe_dir);
        snprintf(buf[2], sizeof(buf[2]), "%s/gameinfo", exe_dir);
        snprintf(buf[3], sizeof(buf[3]), "%s/../../mame folders/data/gameinfo", exe_dir);
        snprintf(buf[4], sizeof(buf[4]), "%s/../mame folders/data/gameinfo", exe_dir);
    }
    buf[5][0] = 0;
    snprintf(buf[6], sizeof(buf[6]), "gameinfo");
    cands[0] = buf[0]; cands[1] = buf[1]; cands[2] = buf[2];
    cands[3] = buf[3]; cands[4] = buf[4]; cands[5] = buf[5];
    cands[6] = buf[6]; cands[7] = NULL;
    for (i = 0; cands[i]; i++)
    {
        if (cands[i][0] && gi_is_dir(cands[i]))
        {
            snprintf(out, cap, "%s", cands[i]);
            return 1;
        }
    }
    return 0;
}

static void gi_canon_seq(const char *seq, char *out, size_t cap)
{
    char buf[256], *tok, *save = NULL, part[64];
    size_t used = 0;
    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (!seq)
        return;
    snprintf(buf, sizeof(buf), "%s", seq);
    for (tok = strtok_r(buf, " \t\r\n,;|", &save); tok;
         tok = strtok_r(NULL, " \t\r\n,;|", &save))
    {
        if (!mi_step_canonical(tok, part, sizeof(part)))
            continue;
        if (!strcmp(part, "-"))
            continue;
        if (used + strlen(part) + 2 >= cap)
            break;
        if (used)
            out[used++] = ' ';
        {
            size_t k;
            for (k = 0; part[k] && used + 1 < cap; k++)
            {
                char c = part[k];
                out[used++] = c == '+' ? ' ' : c;
            }
        }
    }
    while (used > 0 && out[used - 1] == ' ')
        used--;
    out[used] = 0;
}

int gi_lookup_move_label(const char *character, const char *sequence,
                         char *out, size_t cap)
{
    const char *dir = getenv("ROMSETBOR_GAMEINFO_DIR");
    const char *key = getenv("ROMSETBOR_GAME_KEY");
    char seq[256], alt[256];
    gi_info info;
    int ci, i, j;

    if (!out || cap == 0)
        return 0;
    out[0] = 0;
    if (!dir || !dir[0] || !key || !key[0])
        return 0;
    gi_canon_seq(sequence, seq, sizeof(seq));
    if (!seq[0] && sequence && sequence[0])
        snprintf(seq, sizeof(seq), "%s", sequence);
    if (!seq[0])
        return 0;
    if (!gi_load(dir, key, &info))
        return 0;

    ci = -1;
    if (character && character[0])
        ci = gi_find_character(&info, character);
    if (ci >= 0)
    {
        for (i = 0; i < info.characters[ci].move_count; i++)
        {
            gi_move *m = &info.characters[ci].moves[i];
            gi_canon_seq(m->input, alt, sizeof(alt));
            if (!strcmp(alt, seq))
            {
                const char *label = m->has_name && m->name[0] ? m->name : m->auto_label;
                snprintf(out, cap, "%s", label);
                gi_info_free(&info);
                return out[0] != 0;
            }
        }
    }
    else if (!character || !character[0])
    {
        int matches = 0;
        const char *label = NULL;
        gi_move *found = NULL;
        for (i = 0; i < info.char_count; i++)
        {
            for (j = 0; j < info.characters[i].move_count; j++)
            {
                gi_move *m = &info.characters[i].moves[j];
                gi_canon_seq(m->input, alt, sizeof(alt));
                if (!strcmp(alt, seq))
                {
                    matches++;
                    found = m;
                }
            }
        }
        if (matches == 1 && found)
        {
            label = found->has_name && found->name[0] ? found->name : found->auto_label;
            snprintf(out, cap, "%s", label);
            gi_info_free(&info);
            return out[0] != 0;
        }
    }
    gi_info_free(&info);
    return 0;
}
