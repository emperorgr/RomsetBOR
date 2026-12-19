/*
 * RomsetBOR - per-game move macros (one button = special move).
 *
 * Included once by every supported engine's openbor.c after the engine
 * headers, exactly like fb_cheats_impl.h.  The per-engine partial link makes
 * every symbol private to that engine.
 *
 * The macro player injects synthetic input into the same per-player input
 * fields that inputrefresh() feeds into the engine's combo history, so
 * check_combo()/match_combo()/check_costmove() see ordinary press edges.
 * Forward/back tokens are resolved against the entity's facing on every
 * injected step because the engine only sees physical LEFT/RIGHT and derives
 * FLAG_FORWARD/FLAG_BACKWARD itself (see inputrefresh / resolve_direction).
 */

#ifndef FB_MACROS_IMPL_H
#define FB_MACROS_IMPL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include "ob_api.h"

#ifndef OB_ENGINE_NUM
#define OB_ENGINE_NUM 0
#endif

#ifndef FB_MACRO_STR2
#define FB_MACRO_STR2(x) #x
#define FB_MACRO_STR(x) FB_MACRO_STR2(x)
#endif
#ifndef OB_ENGINE_ID_STR
#define OB_ENGINE_ID_STR FB_MACRO_STR(OB_ENGINE_ID)
#endif

/* Engine globals (openbor.c) that the headers do not always declare. */
void writeToLogFile(const char *msg, ...);
extern char packfile[];
extern s_player player[MAX_PLAYERS];
extern s_level *level;
extern char *currentScene;
extern const ob_host *libretro_host;
uint32_t control_get_pad_state(int port);

#if OB_ENGINE_NUM >= 7530
extern e_screen_status screen_status;
#else
extern int selectScreen;
extern int titleScreen;
extern int gameOver;
extern int hallOfFame;
extern int showComplete;
#endif
#if OB_ENGINE_NUM >= 4432
extern a_playrecstatus *playrecstatus;
#endif

#define FB_MACRO_MAX_ENTRIES 64
#define FB_MACRO_MAX_STEPS   12
#define FB_MACRO_MAX_KEYS    4
#define FB_MACRO_MAX_SPAN    12

#define FB_MD_UP    0x01u
#define FB_MD_DOWN  0x02u
#define FB_MD_FWD   0x04u
#define FB_MD_BACK  0x08u
#define FB_MD_LEFT  0x10u
#define FB_MD_RIGHT 0x20u

typedef struct
{
    uint32_t    dir_sem;
    uint64_t    fixed_flags;
    int         delay;
    int         hold;
    char        token[32];
} fb_macro_step;

typedef struct
{
    unsigned int pad_mask;
    int          key_count;
    char         keys[FB_MACRO_MAX_KEYS][32];
    char         text[128];
    int          prev_down;
} fb_macro_trigger;

typedef struct
{
    int              used;
    int              player;          /* 0..3 */
    int              has_character;
    char             character[64];
    char             name[64];
    fb_macro_trigger trigger;
    int              step_count;
    fb_macro_step    steps[FB_MACRO_MAX_STEPS];
} fb_macro_entry;

typedef struct
{
    int active;           /* entry index or -1 */
    int step_index;
    int delay_left;
    int in_step;
    int hold_left;
    int force_release;
    int last_inject_frame;
    int last_macro_index;
    int last_step_index;
    int last_facing;
    int last_anim;
    int pframe;
    uint64_t synth_prev;
} fb_macro_player_state;

static fb_macro_entry fb_macros[FB_MACRO_MAX_ENTRIES];
static int fb_macro_count;
static int fb_macro_loaded;
static int fb_macro_test;
static int fb_macro_parse_errors;
static fb_macro_player_state fb_macro_ps[MAX_PLAYERS];

/* ------------------------------------------------------------------------- */
/* Small string helpers                                                      */
/* ------------------------------------------------------------------------- */

static int fb_macro_ci_equal(const char *a, const char *b)
{
    if (!a || !b)
        return 0;
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

static void fb_macro_copy_trim(const char *in, char *out, size_t cap)
{
    size_t len = 0;
    if (!out || !cap)
        return;
    out[0] = 0;
    if (!in)
        return;
    while (*in && isspace((unsigned char)*in))
        in++;
    while (*in && len + 1 < cap)
        out[len++] = *in++;
    while (len > 0 && isspace((unsigned char)out[len - 1]))
        len--;
    out[len] = 0;
}

static void fb_macro_json_escape(const char *in, char *out, size_t cap)
{
    size_t used = 0;
    const unsigned char *p = (const unsigned char *)(in ? in : "");
    if (!out || cap == 0)
        return;
    while (*p && used + 7 < cap)
    {
        if (*p == '"' || *p == '\\')
        {
            out[used++] = '\\';
            out[used++] = (char)*p++;
        }
        else if (*p < 0x20)
        {
            used += (size_t)snprintf(out + used, cap - used, "\\u%04x", (unsigned)*p++);
        }
        else
        {
            out[used++] = (char)*p++;
        }
    }
    out[used] = 0;
}

static void fb_macro_log_json(const char *line)
{
    if (!line)
        return;
    writeToLogFile("ROMBOR_MACRO_JSON %s\n", line);
    if (fb_macro_test)
    {
        fprintf(stderr, "ROMBOR_MACRO_JSON %s\n", line);
        fflush(stderr);
    }
}

static void fb_macro_warn(const char *fmt, ...)
{
    char msg[700];
    char esc[1024];
    char json[1400];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    writeToLogFile("macros: warning: %s\n", msg);
    fb_macro_json_escape(msg, esc, sizeof(esc));
    snprintf(json, sizeof(json), "{\"event\":\"warning\",\"engine\":\"%s\",\"message\":\"%s\"}",
             OB_ENGINE_ID_STR, esc);
    fb_macro_log_json(json);
    if (fb_macro_test)
    {
        fprintf(stderr, "macros: warning: %s\n", msg);
        fflush(stderr);
    }
}

/* ------------------------------------------------------------------------- */
/* Minimal JSON parser                                                       */
/* ------------------------------------------------------------------------- */

enum { FB_MJ_NULL, FB_MJ_BOOL, FB_MJ_NUM, FB_MJ_STR, FB_MJ_ARR, FB_MJ_OBJ };

typedef struct fb_mj
{
    int type;
    long long num;
    int boolean;
    char *str;
    struct fb_mj **items;
    char **keys;
    int count;
    int cap;
} fb_mj;

typedef struct
{
    const char *p;
    int error;
    int depth;
    int nodes;
} fb_mj_parser;

static void fb_mj_free(fb_mj *v)
{
    int i;
    if (!v)
        return;
    if (v->type == FB_MJ_ARR || v->type == FB_MJ_OBJ)
    {
        for (i = 0; i < v->count; i++)
        {
            if (v->keys && v->keys[i])
                free(v->keys[i]);
            if (v->items && v->items[i])
                fb_mj_free(v->items[i]);
        }
        free(v->keys);
        free(v->items);
    }
    free(v->str);
    free(v);
}

static fb_mj *fb_mj_new(int type)
{
    fb_mj *v = (fb_mj *)calloc(1, sizeof(fb_mj));
    if (v)
        v->type = type;
    return v;
}

static void fb_mj_skip_ws(fb_mj_parser *ps)
{
    while (ps->p && *ps->p && isspace((unsigned char)*ps->p))
        ps->p++;
}

static int fb_mj_push(fb_mj *parent, char *key, fb_mj *item)
{
    if (!parent || !item)
        return 0;
    if (parent->count >= parent->cap)
    {
        int ncap = parent->cap ? parent->cap * 2 : 8;
        fb_mj **ni = (fb_mj **)realloc(parent->items, (size_t)ncap * sizeof(*ni));
        if (!ni)
            return 0;
        parent->items = ni;
        if (parent->type == FB_MJ_OBJ)
        {
            char **nk = (char **)realloc(parent->keys, (size_t)ncap * sizeof(*nk));
            if (!nk)
                return 0;
            parent->keys = nk;
        }
        parent->cap = ncap;
    }
    parent->items[parent->count] = item;
    if (parent->type == FB_MJ_OBJ)
        parent->keys[parent->count] = key;
    parent->count++;
    return 1;
}

static int fb_mj_hex(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static unsigned int fb_mj_utf8(char *out, size_t cap, size_t used, unsigned int cp)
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
    else
    {
        if (used + 3 < cap)
        {
            out[used++] = (char)(0xE0 | (cp >> 12));
            out[used++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[used++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    return (unsigned int)used;
}

static char *fb_mj_parse_string(fb_mj_parser *ps)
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
        if (c == '\\')
        {
            char e = *ps->p++;
            if (!e)
            {
                ps->error = 1;
                break;
            }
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
                    int h = fb_mj_hex((unsigned char)*ps->p);
                    if (h < 0)
                    {
                        ps->error = 1;
                        break;
                    }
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
                used = (size_t)fb_mj_utf8(out, cap, used, cp);
                continue;
            }
            else
            {
                ps->error = 1;
                break;
            }
        }
        if (c < 0x20)
        {
            ps->error = 1;
            break;
        }
        if (used + 8 >= cap)
        {
            char *n = (char *)realloc(out, cap * 2);
            if (!n)
            {
                ps->error = 1;
                break;
            }
            out = n;
            cap *= 2;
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

static fb_mj *fb_mj_parse_value(fb_mj_parser *ps);

static fb_mj *fb_mj_parse_array(fb_mj_parser *ps)
{
    fb_mj *arr = fb_mj_new(FB_MJ_ARR);
    if (!arr) { ps->error = 1; return NULL; }
    ps->p++; /* [ */
    fb_mj_skip_ws(ps);
    if (*ps->p == ']')
    {
        ps->p++;
        return arr;
    }
    for (;;)
    {
        fb_mj *item;
        fb_mj_skip_ws(ps);
        item = fb_mj_parse_value(ps);
        if (!item || !fb_mj_push(arr, NULL, item))
        {
            fb_mj_free(item);
            ps->error = 1;
            break;
        }
        fb_mj_skip_ws(ps);
        if (*ps->p == ',')
        {
            ps->p++;
            continue;
        }
        if (*ps->p == ']')
        {
            ps->p++;
            break;
        }
        ps->error = 1;
        break;
    }
    if (ps->error)
    {
        fb_mj_free(arr);
        return NULL;
    }
    return arr;
}

static fb_mj *fb_mj_parse_object(fb_mj_parser *ps)
{
    fb_mj *obj = fb_mj_new(FB_MJ_OBJ);
    if (!obj) { ps->error = 1; return NULL; }
    ps->p++; /* { */
    fb_mj_skip_ws(ps);
    if (*ps->p == '}')
    {
        ps->p++;
        return obj;
    }
    for (;;)
    {
        char *key;
        fb_mj *val;
        fb_mj_skip_ws(ps);
        key = fb_mj_parse_string(ps);
        if (!key)
        {
            ps->error = 1;
            break;
        }
        fb_mj_skip_ws(ps);
        if (*ps->p != ':')
        {
            free(key);
            ps->error = 1;
            break;
        }
        ps->p++;
        fb_mj_skip_ws(ps);
        val = fb_mj_parse_value(ps);
        if (!val || !fb_mj_push(obj, key, val))
        {
            free(key);
            fb_mj_free(val);
            ps->error = 1;
            break;
        }
        fb_mj_skip_ws(ps);
        if (*ps->p == ',')
        {
            ps->p++;
            continue;
        }
        if (*ps->p == '}')
        {
            ps->p++;
            break;
        }
        ps->error = 1;
        break;
    }
    if (ps->error)
    {
        fb_mj_free(obj);
        return NULL;
    }
    return obj;
}

static fb_mj *fb_mj_parse_number(fb_mj_parser *ps)
{
    const char *start = ps->p;
    char *end = NULL;
    fb_mj *v = fb_mj_new(FB_MJ_NUM);
    if (!v) { ps->error = 1; return NULL; }
    if (*ps->p == '-') ps->p++;
    if (!isdigit((unsigned char)*ps->p)) { ps->error = 1; fb_mj_free(v); return NULL; }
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
    v->num = strtoll(start, &end, 10);
    return v;
}

static fb_mj *fb_mj_parse_value(fb_mj_parser *ps)
{
    fb_mj *v = NULL;
    fb_mj_skip_ws(ps);
    if (++ps->nodes > 30000 || ++ps->depth > 32)
    {
        ps->error = 1;
        ps->depth--;
        return NULL;
    }
    switch (*ps->p)
    {
    case '"':
        v = fb_mj_new(FB_MJ_STR);
        if (v) v->str = fb_mj_parse_string(ps);
        if (v && !v->str) { fb_mj_free(v); v = NULL; }
        break;
    case '[':
        v = fb_mj_parse_array(ps);
        break;
    case '{':
        v = fb_mj_parse_object(ps);
        break;
    case 't':
        if (strncmp(ps->p, "true", 4) == 0)
        {
            ps->p += 4;
            v = fb_mj_new(FB_MJ_BOOL);
            if (v) v->boolean = 1;
        }
        else ps->error = 1;
        break;
    case 'f':
        if (strncmp(ps->p, "false", 5) == 0)
        {
            ps->p += 5;
            v = fb_mj_new(FB_MJ_BOOL);
        }
        else ps->error = 1;
        break;
    case 'n':
        if (strncmp(ps->p, "null", 4) == 0)
        {
            ps->p += 4;
            v = fb_mj_new(FB_MJ_NULL);
        }
        else ps->error = 1;
        break;
    default:
        if (*ps->p == '-' || isdigit((unsigned char)*ps->p))
            v = fb_mj_parse_number(ps);
        else
            ps->error = 1;
        break;
    }
    ps->depth--;
    if (ps->error)
    {
        fb_mj_free(v);
        return NULL;
    }
    return v;
}

static fb_mj *fb_mj_get(fb_mj *obj, const char *key)
{
    int i;
    if (!obj || obj->type != FB_MJ_OBJ)
        return NULL;
    for (i = 0; i < obj->count; i++)
        if (obj->keys[i] && fb_macro_ci_equal(obj->keys[i], key))
            return obj->items[i];
    return NULL;
}

static int fb_mj_int(fb_mj *obj, const char *key, int *out, int *found)
{
    fb_mj *v = fb_mj_get(obj, key);
    if (found) *found = 0;
    if (!v)
        return 1;
    if (found) *found = 1;
    if (v->type == FB_MJ_NUM)
    {
        *out = (int)v->num;
        return 1;
    }
    if (v->type == FB_MJ_STR && v->str && v->str[0])
    {
        char *end = NULL;
        long x = strtol(v->str, &end, 10);
        if (end && *end == 0 && end != v->str)
        {
            *out = (int)x;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Token / trigger parsing                                                   */
/* ------------------------------------------------------------------------- */

static int fb_macro_key_name_valid(const char *name)
{
    static const char *const names[] = {
        "return", "enter", "escape", "esc", "tab", "backspace",
        "space", "spacebar", "up", "down", "left", "right",
        "left shift", "right shift", "lshift", "rshift",
        "left ctrl", "right ctrl", "lctrl", "rctrl",
        "left alt", "right alt", "lalt", "ralt",
        "insert", "delete", "home", "end", "page up", "page down",
        "pageup", "pagedown", "capslock", "printscreen", "scrolllock",
        "pause", "menu", "plus", "minus", "equals", "comma", "period",
        "slash", "semicolon", "quote", "left bracket", "right bracket",
        "backslash", "grave", "keypad enter", "keypad +", "keypad -",
        "keypad *", "keypad /", NULL
    };
    char low[48];
    size_t i, n;
    int k;

    fb_macro_copy_trim(name, low, sizeof(low));
    n = strlen(low);
    if (!n)
        return 0;
    for (i = 0; i < n; i++)
        low[i] = (char)tolower((unsigned char)low[i]);
    if (n == 1 && isalnum((unsigned char)low[0]))
        return 1;
    if (low[0] == 'f' && n >= 2 && n <= 3 && isdigit((unsigned char)low[1]))
    {
        int num = atoi(low + 1);
        return num >= 1 && num <= 24;
    }
    for (k = 0; names[k]; k++)
        if (strcmp(low, names[k]) == 0)
            return 1;
    if (strncmp(low, "keypad ", 7) == 0 && strlen(low) == 8 && isdigit((unsigned char)low[7]))
        return 1;
    return 0;
}

/* Map a lower-case key name to the SDL_GetKeyName spelling so the standalone
 * host callback can always resolve it. */
static void fb_macro_canonical_key(const char *in, char *out, size_t cap)
{
    static const struct { const char *low; const char *canon; } aliases[] = {
        { "return", "Return" }, { "enter", "Return" },
        { "escape", "Escape" }, { "esc", "Escape" },
        { "tab", "Tab" }, { "backspace", "Backspace" },
        { "space", "Space" }, { "spacebar", "Space" },
        { "up", "Up" }, { "down", "Down" }, { "left", "Left" }, { "right", "Right" },
        { "left shift", "Left Shift" }, { "lshift", "Left Shift" },
        { "right shift", "Right Shift" }, { "rshift", "Right Shift" },
        { "left ctrl", "Left Ctrl" }, { "lctrl", "Left Ctrl" },
        { "right ctrl", "Right Ctrl" }, { "rctrl", "Right Ctrl" },
        { "left alt", "Left Alt" }, { "lalt", "Left Alt" },
        { "right alt", "Right Alt" }, { "ralt", "Right Alt" },
        { "insert", "Insert" }, { "delete", "Delete" },
        { "home", "Home" }, { "end", "End" },
        { "page up", "Page Up" }, { "pageup", "Page Up" },
        { "page down", "Page Down" }, { "pagedown", "Page Down" },
        { "capslock", "Caps Lock" }, { "printscreen", "Print Screen" },
        { "scrolllock", "Scroll Lock" }, { "pause", "Pause" }, { "menu", "Menu" },
        { "keypad enter", "Keypad Enter" }, { "keypad +", "Keypad +" },
        { "keypad -", "Keypad -" }, { "keypad *", "Keypad *" }, { "keypad /", "Keypad /" },
        { "plus", "+" }, { "minus", "-" }, { "equals", "=" }, { "comma", "," },
        { "period", "." }, { "slash", "/" }, { "semicolon", ";" }, { "quote", "'" },
        { "left bracket", "[" }, { "right bracket", "]" }, { "backslash", "\\" },
        { "grave", "`" }, { NULL, NULL }
    };
    char low[48];
    size_t i, n;
    int k;
    fb_macro_copy_trim(in, low, sizeof(low));
    n = strlen(low);
    for (i = 0; i < n; i++) low[i] = (char)tolower((unsigned char)low[i]);
    if (n == 1 && low[0] >= 'a' && low[0] <= 'z')
    {
        snprintf(out, cap, "%c", (char)toupper((unsigned char)low[0]));
        return;
    }
    if (n == 1 && low[0] >= '0' && low[0] <= '9')
    {
        snprintf(out, cap, "%c", low[0]);
        return;
    }
    if (low[0] == 'f' && n >= 2 && n <= 3 && isdigit((unsigned char)low[1]))
    {
        snprintf(out, cap, "F%d", atoi(low + 1));
        return;
    }
    if (strncmp(low, "keypad ", 7) == 0 && n == 8 && isdigit((unsigned char)low[7]))
    {
        snprintf(out, cap, "Keypad %c", low[7]);
        return;
    }
    for (k = 0; aliases[k].low; k++)
    {
        if (strcmp(low, aliases[k].low) == 0)
        {
            snprintf(out, cap, "%s", aliases[k].canon);
            return;
        }
    }
    snprintf(out, cap, "%s", low);
}

static int fb_macro_parse_trigger_token(const char *raw, fb_macro_trigger *t)
{
    char tok[64], low[64], *p;
    size_t i;
    fb_macro_copy_trim(raw, tok, sizeof(tok));
    if (!tok[0])
        return 0;
    if (strncmp(tok, "key:", 4) == 0 || strncmp(tok, "k:", 2) == 0)
    {
        p = tok + (tok[0] == 'k' && tok[1] == ':' ? 2 : 4);
        fb_macro_copy_trim(p, low, sizeof(low));
        if (!fb_macro_key_name_valid(low))
            return 0;
        if (t->key_count >= FB_MACRO_MAX_KEYS)
            return 0;
        fb_macro_canonical_key(low, t->keys[t->key_count], sizeof(t->keys[t->key_count]));
        t->key_count++;
        return 1;
    }
    if (strncmp(tok, "pad:", 4) == 0 || strncmp(tok, "joy:", 4) == 0 ||
        strncmp(tok, "gc:", 3) == 0 || strncmp(tok, "button:", 7) == 0)
    {
        p = tok + (strchr(tok, ':') - tok) + 1;
        fb_macro_copy_trim(p, tok, sizeof(tok));
    }
    if (strncmp(tok, "rp:", 3) == 0 || strncmp(tok, "retropad:", 9) == 0)
    {
        static const struct { const char *name; int bit; } rp[] = {
            { "b", 0 }, { "y", 1 }, { "select", 2 }, { "start", 3 },
            { "up", 4 }, { "down", 5 }, { "left", 6 }, { "right", 7 },
            { "a", 8 }, { "x", 9 }, { "l", 10 }, { "r", 11 },
            { "l2", 12 }, { "r2", 13 }, { "l3", 14 }, { "r3", 15 },
            { NULL, 0 }
        };
        p = tok + (tok[0] == 'r' && tok[1] == 'p' ? 3 : 9);
        fb_macro_copy_trim(p, low, sizeof(low));
        for (i = 0; i < strlen(low); i++) low[i] = (char)tolower((unsigned char)low[i]);
        for (i = 0; rp[i].name; i++)
        {
            if (strcmp(low, rp[i].name) == 0)
            {
                t->pad_mask |= 1u << rp[i].bit;
                return 1;
            }
        }
        return 0;
    }
    fb_macro_copy_trim(tok, low, sizeof(low));
    for (i = 0; i < strlen(low); i++) low[i] = (char)tolower((unsigned char)low[i]);
    {
        static const struct { const char *name; int bit; } pads[] = {
            /* Physical Xbox/SDL labels -> RetroPad bit used by control.c.
             * Xbox A (south) is RetroPad B (0), Xbox B (east) is RetroPad A (8),
             * Xbox X (west) is RetroPad Y (1), Xbox Y (north) is RetroPad X (9). */
            { "a", 0 }, { "south", 0 },
            { "b", 8 }, { "east", 8 },
            { "x", 1 }, { "west", 1 },
            { "y", 9 }, { "north", 9 },
            { "lb", 10 }, { "l1", 10 }, { "leftshoulder", 10 }, { "left bumper", 10 },
            { "rb", 11 }, { "r1", 11 }, { "rightshoulder", 11 }, { "right bumper", 11 },
            { "lt", 12 }, { "l2", 12 }, { "lefttrigger", 12 }, { "left trigger", 12 },
            { "rt", 13 }, { "r2", 13 }, { "righttrigger", 13 }, { "right trigger", 13 },
            { "l3", 14 }, { "ls", 14 }, { "leftstick", 14 }, { "left stick", 14 },
            { "r3", 15 }, { "rs", 15 }, { "rightstick", 15 }, { "right stick", 15 },
            { "select", 2 }, { "back", 2 }, { "view", 2 },
            { "start", 3 }, { "menu", 3 },
            { "up", 4 }, { "dpadup", 4 }, { "dpup", 4 }, { "d-pad up", 4 },
            { "down", 5 }, { "dpaddown", 5 }, { "dpdown", 5 }, { "d-pad down", 5 },
            { "left", 6 }, { "dpadleft", 6 }, { "dpleft", 6 }, { "d-pad left", 6 },
            { "right", 7 }, { "dpadright", 7 }, { "dpright", 7 }, { "d-pad right", 7 },
            { NULL, 0 }
        };
        for (i = 0; pads[i].name; i++)
        {
            if (strcmp(low, pads[i].name) == 0)
            {
                t->pad_mask |= 1u << pads[i].bit;
                return 1;
            }
        }
    }
    /* A bare keyboard key (single character, F1..F12, Return, Space, ...). */
    if (fb_macro_key_name_valid(tok))
    {
        if (t->key_count >= FB_MACRO_MAX_KEYS)
            return 0;
        fb_macro_canonical_key(tok, t->keys[t->key_count], sizeof(t->keys[t->key_count]));
        t->key_count++;
        return 1;
    }
    return 0;
}

static int fb_macro_parse_trigger(const char *text, fb_macro_trigger *t)
{
    char work[128], part[64];
    size_t i, n, start;
    memset(t, 0, sizeof(*t));
    if (!text)
        return 0;
    fb_macro_copy_trim(text, work, sizeof(work));
    if (!work[0])
        return 0;
    snprintf(t->text, sizeof(t->text), "%s", work);
    n = strlen(work);
    start = 0;
    for (i = 0; i <= n; i++)
    {
        if (i == n || work[i] == '+')
        {
            size_t len = i - start;
            if (len == 0 || len >= sizeof(part))
                return 0;
            memcpy(part, work + start, len);
            part[len] = 0;
            if (!fb_macro_parse_trigger_token(part, t))
                return 0;
            start = i + 1;
        }
    }
    return (t->pad_mask != 0 || t->key_count > 0);
}

static int fb_macro_step_token_part(const char *raw, uint32_t *dir_sem, uint64_t *flags)
{
    char tok[32];
    size_t i;
    fb_macro_copy_trim(raw, tok, sizeof(tok));
    if (!tok[0])
        return 0;
    for (i = 0; tok[i]; i++)
        tok[i] = (char)toupper((unsigned char)tok[i]);
    if (strcmp(tok, "-") == 0 || strcmp(tok, "NONE") == 0 ||
        strcmp(tok, "NEUTRAL") == 0 || strcmp(tok, "N") == 0)
        return 1;
    if (strcmp(tok, "U") == 0 || strcmp(tok, "UP") == 0) { *dir_sem |= FB_MD_UP; return 1; }
    if (strcmp(tok, "D") == 0 || strcmp(tok, "DOWN") == 0) { *dir_sem |= FB_MD_DOWN; return 1; }
    if (strcmp(tok, "F") == 0 || strcmp(tok, "FORWARD") == 0) { *dir_sem |= FB_MD_FWD; return 1; }
    if (strcmp(tok, "B") == 0 || strcmp(tok, "BACK") == 0 || strcmp(tok, "BACKWARD") == 0) { *dir_sem |= FB_MD_BACK; return 1; }
    if (strcmp(tok, "L") == 0 || strcmp(tok, "LEFT") == 0) { *dir_sem |= FB_MD_LEFT; return 1; }
    if (strcmp(tok, "R") == 0 || strcmp(tok, "RIGHT") == 0) { *dir_sem |= FB_MD_RIGHT; return 1; }
    if (strcmp(tok, "UF") == 0 || strcmp(tok, "UPF") == 0 || strcmp(tok, "UPFWD") == 0) { *dir_sem |= FB_MD_UP | FB_MD_FWD; return 1; }
    if (strcmp(tok, "UB") == 0 || strcmp(tok, "UPB") == 0 || strcmp(tok, "UPBACK") == 0) { *dir_sem |= FB_MD_UP | FB_MD_BACK; return 1; }
    if (strcmp(tok, "DF") == 0 || strcmp(tok, "DOWNF") == 0 || strcmp(tok, "DOWNFWD") == 0) { *dir_sem |= FB_MD_DOWN | FB_MD_FWD; return 1; }
    if (strcmp(tok, "DB") == 0 || strcmp(tok, "DOWNB") == 0 || strcmp(tok, "DOWNBACK") == 0) { *dir_sem |= FB_MD_DOWN | FB_MD_BACK; return 1; }
    if (strcmp(tok, "UL") == 0) { *dir_sem |= FB_MD_UP | FB_MD_LEFT; return 1; }
    if (strcmp(tok, "UR") == 0) { *dir_sem |= FB_MD_UP | FB_MD_RIGHT; return 1; }
    if (strcmp(tok, "DL") == 0) { *dir_sem |= FB_MD_DOWN | FB_MD_LEFT; return 1; }
    if (strcmp(tok, "DR") == 0) { *dir_sem |= FB_MD_DOWN | FB_MD_RIGHT; return 1; }
    if (strcmp(tok, "A") == 0 || strcmp(tok, "A1") == 0 || strcmp(tok, "ATTACK") == 0)
    { *flags |= (uint64_t)FLAG_ATTACK; return 1; }
    if (strcmp(tok, "A2") == 0 || strcmp(tok, "ATTACK2") == 0)
    { *flags |= (uint64_t)FLAG_ATTACK2; return 1; }
    if (strcmp(tok, "A3") == 0 || strcmp(tok, "ATTACK3") == 0)
    { *flags |= (uint64_t)FLAG_ATTACK3; return 1; }
    if (strcmp(tok, "A4") == 0 || strcmp(tok, "ATTACK4") == 0)
    { *flags |= (uint64_t)FLAG_ATTACK4; return 1; }
    if (strcmp(tok, "J") == 0 || strcmp(tok, "JUMP") == 0)
    { *flags |= (uint64_t)FLAG_JUMP; return 1; }
    if (strcmp(tok, "S") == 0 || strcmp(tok, "SP") == 0 || strcmp(tok, "SPECIAL") == 0 || strcmp(tok, "K") == 0)
    { *flags |= (uint64_t)FLAG_SPECIAL; return 1; }
    if (strcmp(tok, "ST") == 0 || strcmp(tok, "START") == 0)
    { *flags |= (uint64_t)FLAG_START; return 1; }
    return 0;
}

static int fb_macro_parse_step_string(const char *text, fb_macro_step *step,
                                      int delay, int hold, const char *err)
{
    char work[128], part[32], resolved_token[32];
    size_t i, n, start, outlen = 0;
    uint32_t dir_sem = 0;
    uint64_t flags = 0;
    int has_any = 0;

    memset(step, 0, sizeof(*step));
    if (!text)
        text = "";
    fb_macro_copy_trim(text, work, sizeof(work));
    if (!work[0])
    {
        if (err) fb_macro_warn("%s: empty step token", err);
        return 0;
    }
    n = strlen(work);
    start = 0;
    for (i = 0; i <= n; i++)
    {
        if (i == n || work[i] == '+')
        {
            size_t len = i - start;
            if (len == 0 || len >= sizeof(part))
            {
                if (err) fb_macro_warn("%s: bad token '%s'", err, work);
                return 0;
            }
            memcpy(part, work + start, len);
            part[len] = 0;
            if (!fb_macro_step_token_part(part, &dir_sem, &flags))
            {
                if (err) fb_macro_warn("%s: unknown token '%s'", err, part);
                return 0;
            }
            if (outlen + len + 2 < sizeof(resolved_token))
            {
                if (outlen) resolved_token[outlen++] = '+';
                memcpy(resolved_token + outlen, part, len);
                outlen += len;
                resolved_token[outlen] = 0;
            }
            has_any = 1;
            start = i + 1;
        }
    }
    if (!has_any || (dir_sem == 0 && flags == 0 && !(strcmp(work, "-") == 0 || strcmp(work, "NONE") == 0 || strcmp(work, "NEUTRAL") == 0 || strcmp(work, "N") == 0)))
    {
        if (err && dir_sem == 0 && flags == 0) fb_macro_warn("%s: empty step", err);
    }
    if (dir_sem & FB_MD_FWD && dir_sem & FB_MD_BACK)
    {
        if (err) fb_macro_warn("%s: forward and backward in one step ('%s')", err, work);
        return 0;
    }
    if ((dir_sem & FB_MD_LEFT) && (dir_sem & FB_MD_RIGHT))
    {
        if (err) fb_macro_warn("%s: left and right in one step ('%s')", err, work);
        return 0;
    }
    if (delay < 0) { delay = 0; if (err) fb_macro_warn("%s: negative delay clamped to 0", err); }
    if (delay > 8) { delay = 8; if (err) fb_macro_warn("%s: delay clamped to 8 frames", err); }
    if (hold < 1) { hold = 1; if (err) fb_macro_warn("%s: hold clamped to 1 frame", err); }
    if (hold > 4) { hold = 4; if (err) fb_macro_warn("%s: hold clamped to 4 frames", err); }
    step->dir_sem = dir_sem;
    step->fixed_flags = flags;
    step->delay = delay;
    step->hold = hold;
    if (resolved_token[0])
        snprintf(step->token, sizeof(step->token), "%s", resolved_token);
    else
        fb_macro_copy_trim(text, step->token, sizeof(step->token));
    return 1;
}

static int fb_macro_parse_step_value(fb_mj *v, fb_macro_step *step, int index, int entry_no, int *delay_out, int *hold_out)
{
    char err[160];
    int delay = 0, hold = 1, found = 0;
    snprintf(err, sizeof(err), "macro %d step %d", entry_no + 1, index + 1);
    if (!v)
        return 0;
    if (v->type == FB_MJ_STR)
    {
        if (!fb_macro_parse_step_string(v->str, step, 0, 1, err))
            return 0;
        *delay_out = step->delay;
        *hold_out = step->hold;
        return 1;
    }
    if (v->type == FB_MJ_OBJ)
    {
        char token[128] = "";
        fb_mj *tv = fb_mj_get(v, "input");
        if (!tv) tv = fb_mj_get(v, "token");
        if (!tv) tv = fb_mj_get(v, "keys");
        if (!tv) tv = fb_mj_get(v, "buttons");
        if (!tv) tv = fb_mj_get(v, "step");
        if (!tv) tv = fb_mj_get(v, "value");
        if (!tv) tv = fb_mj_get(v, "key");
        if (tv)
        {
            if (tv->type != FB_MJ_STR)
            {
                fb_macro_warn("%s: step input is not a string", err);
                return 0;
            }
            snprintf(token, sizeof(token), "%s", tv->str ? tv->str : "");
        }
        else
        {
            snprintf(token, sizeof(token), "-");
        }
        if (!fb_mj_int(v, "delay", &delay, &found))
        { fb_macro_warn("%s: delay is not an integer", err); return 0; }
        if (!found)
        {
            fb_mj *wv = fb_mj_get(v, "wait");
            if (!wv) wv = fb_mj_get(v, "gap");
            if (!wv) wv = fb_mj_get(v, "before");
            if (wv)
            {
                if (wv->type == FB_MJ_NUM) delay = (int)wv->num;
                else if (wv->type == FB_MJ_STR && wv->str) delay = atoi(wv->str);
                else { fb_macro_warn("%s: wait is not an integer", err); return 0; }
            }
        }
        if (!fb_mj_int(v, "hold", &hold, &found))
        { fb_macro_warn("%s: hold is not an integer", err); return 0; }
        if (!found)
        {
            fb_mj *fv = fb_mj_get(v, "frames");
            if (!fv) fv = fb_mj_get(v, "duration");
            if (fv)
            {
                if (fv->type == FB_MJ_NUM) hold = (int)fv->num;
                else if (fv->type == FB_MJ_STR && fv->str) hold = atoi(fv->str);
                else { fb_macro_warn("%s: frames is not an integer", err); return 0; }
            }
        }
        if (!fb_macro_parse_step_string(token, step, delay, hold, err))
            return 0;
        *delay_out = step->delay;
        *hold_out = step->hold;
        return 1;
    }
    fb_macro_warn("%s: step must be a string or object", err);
    return 0;
}

static int fb_macro_add_sequence_string(fb_macro_entry *entry, const char *text, int entry_no)
{
    char work[512], part[64], err[160];
    size_t i, n, start = 0;
    fb_macro_copy_trim(text, work, sizeof(work));
    n = strlen(work);
    if (!n)
    {
        fb_macro_warn("macro %d: empty sequence", entry_no + 1);
        return 0;
    }
    for (i = 0; i <= n; i++)
    {
        int is_sep = (i == n) || work[i] == ',' || isspace((unsigned char)work[i]);
        if (!is_sep)
            continue;
        if (i > start)
        {
            size_t len = i - start;
            if (entry->step_count >= FB_MACRO_MAX_STEPS)
            {
                fb_macro_warn("macro %d: too many steps (max %d)", entry_no + 1, FB_MACRO_MAX_STEPS);
                return 0;
            }
            if (len >= sizeof(part))
            {
                fb_macro_warn("macro %d: step token too long", entry_no + 1);
                return 0;
            }
            memcpy(part, work + start, len);
            part[len] = 0;
            snprintf(err, sizeof(err), "macro %d step %d", entry_no + 1, entry->step_count + 1);
            if (!fb_macro_parse_step_string(part, &entry->steps[entry->step_count], 0, 1, err))
                return 0;
            entry->step_count++;
        }
        start = i + 1;
    }
    return entry->step_count > 0;
}

static int fb_macro_add_entry(fb_mj *obj, int entry_no)
{
    fb_macro_entry *e;
    char errmsg[220];
    fb_mj *v;
    char trigtext[128] = "";
    int player = 1, found = 0;
    int delay_total = 0;
    int i;

    if (!obj || obj->type != FB_MJ_OBJ)
    {
        fb_macro_warn("entry %d: not an object, skipped", entry_no + 1);
        return 0;
    }
    if (fb_macro_count >= FB_MACRO_MAX_ENTRIES)
    {
        fb_macro_warn("entry %d: too many macros (max %d), skipped", entry_no + 1, FB_MACRO_MAX_ENTRIES);
        return 0;
    }
    snprintf(errmsg, sizeof(errmsg), "entry %d", entry_no + 1);
    e = &fb_macros[fb_macro_count];
    memset(e, 0, sizeof(*e));

    /* trigger */
    v = fb_mj_get(obj, "trigger");
    if (!v) v = fb_mj_get(obj, "button");
    if (!v) v = fb_mj_get(obj, "combo");
    if (!v)
    {
        fb_macro_warn("%s: missing trigger, skipped", errmsg);
        return 0;
    }
    if (v->type == FB_MJ_STR)
    {
        snprintf(trigtext, sizeof(trigtext), "%s", v->str ? v->str : "");
    }
    else if (v->type == FB_MJ_ARR)
    {
        size_t used = 0;
        int k;
        trigtext[0] = 0;
        for (k = 0; k < v->count && k < 4; k++)
        {
            fb_mj *it = v->items[k];
            if (!it || it->type != FB_MJ_STR)
            {
                fb_macro_warn("%s: trigger array must contain strings, skipped", errmsg);
                return 0;
            }
            used += (size_t)snprintf(trigtext + used, sizeof(trigtext) - used,
                                     "%s%s", used ? "+" : "", it->str ? it->str : "");
            if (used >= sizeof(trigtext) - 1) break;
        }
    }
    else if (v->type == FB_MJ_OBJ)
    {
        fb_mj *tv = fb_mj_get(v, "combo");
        if (!tv) tv = fb_mj_get(v, "buttons");
        if (!tv) tv = fb_mj_get(v, "key");
        if (!tv) tv = fb_mj_get(v, "button");
        if (tv && tv->type == FB_MJ_STR)
            snprintf(trigtext, sizeof(trigtext), "%s", tv->str ? tv->str : "");
        else
        {
            fb_macro_warn("%s: invalid trigger object, skipped", errmsg);
            return 0;
        }
    }
    else
    {
        fb_macro_warn("%s: trigger must be a string or string array, skipped", errmsg);
        return 0;
    }
    if (!fb_macro_parse_trigger(trigtext, &e->trigger))
    {
        fb_macro_warn("%s: invalid trigger '%s', skipped", errmsg, trigtext);
        return 0;
    }

    /* player */
    if (!fb_mj_int(obj, "player", &player, &found))
    {
        fb_macro_warn("%s: player is not a number, skipped", errmsg);
        return 0;
    }
    if (!found)
    {
        player = 1;
        (void)fb_mj_int(obj, "port", &player, &found);
    }
    if (player < 1 || player > MAX_PLAYERS)
    {
        fb_macro_warn("%s: player %d is outside 1..%d, skipped", errmsg, player, MAX_PLAYERS);
        return 0;
    }
    e->player = player - 1;

    /* character */
    v = fb_mj_get(obj, "character");
    if (!v) v = fb_mj_get(obj, "model");
    if (!v) v = fb_mj_get(obj, "char");
    if (v)
    {
        if (v->type != FB_MJ_STR)
        {
            fb_macro_warn("%s: character must be a string, skipped", errmsg);
            return 0;
        }
        fb_macro_copy_trim(v->str, e->character, sizeof(e->character));
        if (e->character[0] && strcmp(e->character, "*") != 0)
            e->has_character = 1;
        else
            e->character[0] = 0;
    }

    /* optional name */
    v = fb_mj_get(obj, "name");
    if (v && v->type == FB_MJ_STR)
        fb_macro_copy_trim(v->str, e->name, sizeof(e->name));

    /* sequence */
    v = fb_mj_get(obj, "sequence");
    if (!v) v = fb_mj_get(obj, "steps");
    if (!v) v = fb_mj_get(obj, "inputs");
    if (!v)
    {
        fb_macro_warn("%s: missing sequence, skipped", errmsg);
        return 0;
    }
    if (v->type == FB_MJ_STR)
    {
        if (!fb_macro_add_sequence_string(e, v->str, entry_no))
        {
            fb_macro_warn("%s: invalid sequence, skipped", errmsg);
            return 0;
        }
    }
    else if (v->type == FB_MJ_ARR)
    {
        int k;
        if (v->count <= 0)
        {
            fb_macro_warn("%s: empty sequence, skipped", errmsg);
            return 0;
        }
        if (v->count > FB_MACRO_MAX_STEPS)
        {
            fb_macro_warn("%s: too many steps (%d, max %d), skipped", errmsg, v->count, FB_MACRO_MAX_STEPS);
            return 0;
        }
        for (k = 0; k < v->count; k++)
        {
            int d = 0, h = 1;
            if (!fb_macro_parse_step_value(v->items[k], &e->steps[e->step_count], e->step_count, entry_no, &d, &h))
            {
                fb_macro_warn("%s: bad sequence step %d, entry skipped", errmsg, k + 1);
                memset(e, 0, sizeof(*e));
                return 0;
            }
            e->step_count++;
        }
    }
    else
    {
        fb_macro_warn("%s: sequence must be an array or string, skipped", errmsg);
        return 0;
    }
    if (e->step_count <= 0)
    {
        fb_macro_warn("%s: empty sequence, skipped", errmsg);
        return 0;
    }

    /* Keep the whole injected sequence inside the engine combo window
     * (GAME_SPEED/4 = 50 ticks ~= 12-15 frames at 60 fps). */
    delay_total = 0;
    for (i = 0; i < e->step_count; i++)
        delay_total += e->steps[i].delay + e->steps[i].hold;
    if (delay_total > FB_MACRO_MAX_SPAN)
    {
        fb_macro_warn("%s: sequence span %d frames exceeds combo window, compressing delays/holds", errmsg, delay_total);
        for (i = 0; i < e->step_count; i++)
        {
            e->steps[i].delay = 0;
            e->steps[i].hold = 1;
        }
    }

    e->used = 1;
    fb_macro_count++;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Loading and logging                                                       */
/* ------------------------------------------------------------------------- */

static void fb_macro_make_auto_path(const char *pak, char *out, size_t cap)
{
    size_t len;
    char *base, *dot;
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!pak || !pak[0]) return;
    len = strlen(pak);
    if (len + 16 >= cap) len = cap - 17;
    memcpy(out, pak, len);
    out[len] = 0;
    /* Strip trailing slashes on a directory path. */
    while (len > 1 && (out[len - 1] == '/' || out[len - 1] == '\\'))
        out[--len] = 0;
    base = out;
    {
        char *s1 = strrchr(out, '/');
        char *s2 = strrchr(out, '\\');
        if (s1 || s2)
            base = (s1 > s2 ? s1 : s2) + 1;
    }
    dot = strrchr(base, '.');
    if (dot)
        *dot = 0;
    strncat(out, ".macros.json", cap - strlen(out) - 1);
}

static void fb_macro_load_file(const char *path, int explicit_path)
{
    FILE *f;
    long size;
    char *buf = NULL;
    size_t got;
    fb_mj_parser ps;
    fb_mj *root = NULL;
    fb_mj *arr = NULL;
    int i;
    char abs_path[1024];
    char esc[2048];

    if (!path || !path[0])
        return;
    f = fopen(path, "rb");
    if (!f)
    {
        if (explicit_path)
            fb_macro_warn("cannot open macro file '%s'", path);
        return;
    }
    if (fseek(f, 0, SEEK_END) != 0)
    {
        fclose(f);
        if (explicit_path)
            fb_macro_warn("cannot seek macro file '%s'", path);
        return;
    }
    size = ftell(f);
    if (size < 0 || size > 2 * 1024 * 1024)
    {
        fclose(f);
        fb_macro_warn("macro file '%s' is too large or unreadable, ignored", path);
        return;
    }
    rewind(f);
    buf = (char *)malloc((size_t)size + 2);
    if (!buf)
    {
        fclose(f);
        fb_macro_warn("out of memory reading macro file '%s'", path);
        return;
    }
    got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[got] = 0;
    if ((unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB &&
        (unsigned char)buf[2] == 0xBF)
        memmove(buf, buf + 3, got >= 3 ? got - 2 : 0);

    memset(&ps, 0, sizeof(ps));
    ps.p = buf;
    fb_mj_skip_ws(&ps);
    root = fb_mj_parse_value(&ps);
    fb_mj_skip_ws(&ps);
    if (!root || ps.error || *ps.p)
    {
        fb_macro_warn("macro file '%s' is not valid JSON, ignored", path);
        fb_mj_free(root);
        free(buf);
        return;
    }
    free(buf);

    if (root->type == FB_MJ_ARR)
        arr = root;
    else if (root->type == FB_MJ_OBJ)
    {
        arr = fb_mj_get(root, "macros");
        if (!arr) arr = fb_mj_get(root, "entries");
        if (!arr && fb_mj_get(root, "trigger"))
            arr = root; /* single entry object */
    }
    if (!arr || (arr->type != FB_MJ_ARR && arr->type != FB_MJ_OBJ))
    {
        fb_macro_warn("macro file '%s' has no macros array, ignored", path);
        fb_mj_free(root);
        return;
    }
    if (arr->type == FB_MJ_OBJ)
    {
        (void)fb_macro_add_entry(arr, 0);
    }
    else
    {
        for (i = 0; i < arr->count; i++)
        {
            if (!fb_macro_add_entry(arr->items[i], i))
                fb_macro_parse_errors++;
        }
    }
    fb_mj_free(root);
    snprintf(abs_path, sizeof(abs_path), "%s", path);
    fb_macro_json_escape(abs_path, esc, sizeof(esc));
    {
        char json[2400];
        snprintf(json, sizeof(json),
                 "{\"event\":\"config\",\"engine\":\"%s\",\"file\":\"%s\",\"count\":%d,\"skipped\":%d,\"test\":%s}",
                 OB_ENGINE_ID_STR, esc, fb_macro_count, fb_macro_parse_errors,
                 fb_macro_test ? "true" : "false");
        fb_macro_log_json(json);
    }
    writeToLogFile("macros: loaded %d macro(s) from '%s' (%d skipped)\n",
                   fb_macro_count, path, fb_macro_parse_errors);
}

static void fb_macro_load_once(void)
{
    const char *env_file;
    const char *env_test;
    char auto_path[1024];
    char alt_path[1024];

    if (fb_macro_loaded)
        return;
    fb_macro_loaded = 1;
    fb_macro_count = 0;
    fb_macro_parse_errors = 0;
    env_test = getenv("ROMSETBOR_MACRO_TEST");
    fb_macro_test = (env_test && env_test[0] && strcmp(env_test, "0") != 0) ? 1 : 0;
    {
        int p;
        for (p = 0; p < MAX_PLAYERS; p++)
        {
            fb_macro_ps[p].active = -1;
            fb_macro_ps[p].last_anim = -1;
            fb_macro_ps[p].last_macro_index = -1;
            fb_macro_ps[p].last_step_index = -1;
            fb_macro_ps[p].last_facing = 1;
            fb_macro_ps[p].pframe = 0;
            fb_macro_ps[p].synth_prev = 0;
        }
    }
    env_file = getenv("ROMSETBOR_MACROS_FILE");
    if (env_file && env_file[0])
    {
        fb_macro_load_file(env_file, 1);
        return;
    }
    fb_macro_make_auto_path(packfile, auto_path, sizeof(auto_path));
    fb_macro_load_file(auto_path, 0);
    if (fb_macro_count == 0)
    {
        size_t l;
        snprintf(alt_path, sizeof(alt_path), "%s", packfile);
        l = strlen(alt_path);
        if (l + 13 < sizeof(alt_path))
        {
            strcat(alt_path, ".macros.json");
            fb_macro_load_file(alt_path, 0);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Runtime                                                                   */
/* ------------------------------------------------------------------------- */

static int fb_macro_mode_allowed(int playrecmode)
{
    if (!level || currentScene)
        return 0;
#if OB_ENGINE_NUM >= 7530
    /* Some mods leave the menu/game-start flags set during play; only block
     * the states that actually take the player out of gameplay (the same
     * precedence as fb_engine_get_state). */
    if (screen_status & (IN_SCREEN_SELECT | IN_SCREEN_TITLE |
                         IN_SCREEN_GAME_OVER | IN_SCREEN_HALL_OF_FAME |
                         IN_SCREEN_SHOW_COMPLETE | IN_SCREEN_ENGINE_CREDIT))
        return 0;
#else
    if (selectScreen || titleScreen || gameOver || hallOfFame || showComplete)
        return 0;
#endif
#if OB_ENGINE_NUM >= 4432
    if (playrecmode == A_REC_PLAY)
        return 0;
    if (playrecstatus && playrecstatus->status == A_REC_PLAY)
        return 0;
#else
    (void)playrecmode;
#endif
    return 1;
}

static const char *fb_macro_model_name(entity *e)
{
    s_model *m;
    if (!e)
        return "";
    m = e->defaultmodel;
    if (!m)
        m = e->model;
    if (!m)
        m = &e->modeldata;
    if (m && m->name && m->name[0])
        return m->name;
    return "";
}

static int fb_macro_character_matches(const fb_macro_entry *e, entity *ent)
{
    const char *name;
    if (!e->has_character)
        return 1;
    name = fb_macro_model_name(ent);
    return name[0] && fb_macro_ci_equal(name, e->character);
}

static int fb_macro_key_down(const char *name)
{
    if (libretro_host && libretro_host->raw_key_down)
        return libretro_host->raw_key_down(name);
    return 0;
}

static int fb_macro_trigger_down(const fb_macro_entry *e, int port)
{
    int i;
    if (e->trigger.pad_mask)
    {
        uint32_t raw = control_get_pad_state(port);
        if ((raw & e->trigger.pad_mask) != e->trigger.pad_mask)
            return 0;
    }
    for (i = 0; i < e->trigger.key_count; i++)
        if (!fb_macro_key_down(e->trigger.keys[i]))
            return 0;
    return (e->trigger.pad_mask != 0 || e->trigger.key_count > 0);
}

static uint64_t fb_macro_resolve_step(const fb_macro_step *step, entity *ent, int *facing_right)
{
    uint64_t keys = step->fixed_flags;
    int right = ent ? (ent->direction != 0) : 1;
    if (facing_right) *facing_right = right;
    if (step->dir_sem & FB_MD_UP) keys |= (uint64_t)FLAG_MOVEUP;
    if (step->dir_sem & FB_MD_DOWN) keys |= (uint64_t)FLAG_MOVEDOWN;
    if (step->dir_sem & FB_MD_LEFT) keys |= (uint64_t)FLAG_MOVELEFT;
    if (step->dir_sem & FB_MD_RIGHT) keys |= (uint64_t)FLAG_MOVERIGHT;
    if (step->dir_sem & FB_MD_FWD)
        keys |= (uint64_t)(right ? FLAG_MOVERIGHT : FLAG_MOVELEFT);
    if (step->dir_sem & FB_MD_BACK)
        keys |= (uint64_t)(right ? FLAG_MOVELEFT : FLAG_MOVERIGHT);
    return keys;
}

static void fb_macro_mask_text(uint64_t mask, char *out, size_t cap)
{
    size_t used = 0;
    if (!cap) return;
    out[0] = 0;
    if (!mask)
    {
        snprintf(out, cap, "-");
        return;
    }
    if (mask & (uint64_t)FLAG_MOVEUP) used += (size_t)snprintf(out + used, cap - used, "%sU", used ? "+" : "");
    if (mask & (uint64_t)FLAG_MOVEDOWN) used += (size_t)snprintf(out + used, cap - used, "%sD", used ? "+" : "");
    if (mask & (uint64_t)FLAG_MOVELEFT) used += (size_t)snprintf(out + used, cap - used, "%sL", used ? "+" : "");
    if (mask & (uint64_t)FLAG_MOVERIGHT) used += (size_t)snprintf(out + used, cap - used, "%sR", used ? "+" : "");
    if (mask & (uint64_t)FLAG_ATTACK) used += (size_t)snprintf(out + used, cap - used, "%sA", used ? "+" : "");
    if (mask & (uint64_t)FLAG_ATTACK2) used += (size_t)snprintf(out + used, cap - used, "%sA2", used ? "+" : "");
    if (mask & (uint64_t)FLAG_ATTACK3) used += (size_t)snprintf(out + used, cap - used, "%sA3", used ? "+" : "");
    if (mask & (uint64_t)FLAG_ATTACK4) used += (size_t)snprintf(out + used, cap - used, "%sA4", used ? "+" : "");
    if (mask & (uint64_t)FLAG_JUMP) used += (size_t)snprintf(out + used, cap - used, "%sJ", used ? "+" : "");
    if (mask & (uint64_t)FLAG_SPECIAL) used += (size_t)snprintf(out + used, cap - used, "%sS", used ? "+" : "");
    if (mask & (uint64_t)FLAG_START) used += (size_t)snprintf(out + used, cap - used, "%sST", used ? "+" : "");
    if (!out[0]) snprintf(out, cap, "?");
}

static int fb_macro_is_special_anim(int anim)
{
    switch (anim)
    {
    case ANI_FREESPECIAL:
    case ANI_FREESPECIAL2:
    case ANI_FREESPECIAL3:
    case ANI_FREESPECIAL4:
    case ANI_FREESPECIAL5:
    case ANI_FREESPECIAL6:
    case ANI_FREESPECIAL7:
    case ANI_FREESPECIAL8:
    case ANI_SPECIAL:
    case ANI_SPECIAL2:
        return 1;
    default:
        return 0;
    }
}

static const char *fb_macro_anim_name(int anim)
{
    switch (anim)
    {
    case ANI_FREESPECIAL:  return "freespecial";
    case ANI_FREESPECIAL2: return "freespecial2";
    case ANI_FREESPECIAL3: return "freespecial3";
    case ANI_FREESPECIAL4: return "freespecial4";
    case ANI_FREESPECIAL5: return "freespecial5";
    case ANI_FREESPECIAL6: return "freespecial6";
    case ANI_FREESPECIAL7: return "freespecial7";
    case ANI_FREESPECIAL8: return "freespecial8";
    case ANI_SPECIAL:      return "special";
    case ANI_SPECIAL2:     return "special2";
    default:               return "anim";
    }
}

static void fb_macro_apply_injected(s_player *pl, uint64_t keys, uint64_t *prev_out)
{
    uint64_t prev = *prev_out;
    uint64_t newk = keys & ~prev;
    uint64_t relk = prev & ~keys;
    pl->keys = keys;
    pl->newkeys = newk;
    pl->releasekeys = relk;
    pl->playkeys = newk;
    *prev_out = keys;
}

static void fb_macro_log_inject(int p, const fb_macro_entry *e, int step_index,
                                const fb_macro_step *step, int facing_right,
                                uint64_t keys, uint64_t newk, const char *flag,
                                const char *resolved)
{
    char name_esc[160], char_esc[128], tok_esc[80], res_esc[80];
    char json[900];
    fb_macro_json_escape(e->name, name_esc, sizeof(name_esc));
    fb_macro_json_escape(e->character, char_esc, sizeof(char_esc));
    fb_macro_json_escape(step->token, tok_esc, sizeof(tok_esc));
    fb_macro_json_escape(resolved, res_esc, sizeof(res_esc));
    snprintf(json, sizeof(json),
             "{\"event\":\"inject\",\"engine\":\"%s\",\"player\":%d,\"macro\":%d,"
             "\"name\":\"%s\",\"character\":\"%s\",\"step\":%d,\"token\":\"%s\","
             "\"facing\":\"%s\",\"resolved\":\"%s\",\"phase\":\"%s\","
             "\"keys\":\"0x%llx\",\"newkeys\":\"0x%llx\"}",
             OB_ENGINE_ID_STR, p + 1, (int)(e - fb_macros), name_esc, char_esc,
             step_index + 1, tok_esc, facing_right ? "right" : "left",
             res_esc, flag, (unsigned long long)keys, (unsigned long long)newk);
    fb_macro_log_json(json);
}

void fb_macros_apply_player(int p, s_player *pl, int playrecmode)
{
    entity *ent;
    int i;
    int allowed;
    fb_macro_player_state *ps;

    if (p < 0 || p >= MAX_PLAYERS || !pl)
        return;
    if (!fb_macro_loaded)
        fb_macro_load_once();
    if (fb_macro_count <= 0)
        return;

    ps = &fb_macro_ps[p];
    ps->pframe++;
    ent = pl->ent;

    /* Watch for special/freespecial animations starting after a macro
     * injection (check_combo runs later in the same frame). */
    if (fb_macro_test)
    {
        if (ent && ent->exists)
        {
            int anim = (int)ent->animnum;
            if (anim != ps->last_anim)
            {
                if (ps->last_anim >= 0 && fb_macro_is_special_anim(anim))
                {
                    int since = ps->pframe - ps->last_inject_frame;
                    if (ps->active >= 0 || (ps->last_inject_frame > 0 && since <= 4))
                    {
                        const fb_macro_entry *ae = NULL;
                        char name_esc[160], char_esc[128], json[900];
                        const char *an = fb_macro_anim_name(anim);
                        int lm = ps->last_macro_index;
                        if (ps->active >= 0) lm = ps->active;
                        if (lm >= 0 && lm < fb_macro_count) ae = &fb_macros[lm];
                        fb_macro_json_escape(ae ? ae->name : "", name_esc, sizeof(name_esc));
                        fb_macro_json_escape(ae ? ae->character : "", char_esc, sizeof(char_esc));
                        snprintf(json, sizeof(json),
                                 "{\"event\":\"special\",\"engine\":\"%s\",\"player\":%d,"
                                 "\"macro\":%d,\"name\":\"%s\",\"character\":\"%s\","
                                 "\"step\":%d,\"anim\":%d,\"anim_id\":%d,"
                                 "\"anim_name\":\"%s\",\"recognized\":true,\"source\":\"macro\","
                                 "\"facing\":\"%s\",\"since_inject\":%d}",
                                 OB_ENGINE_ID_STR, p + 1, lm,
                                 name_esc, char_esc, ps->last_step_index + 1,
                                 anim, anim, an, ps->last_facing ? "right" : "left",
                                 since > 0 ? since : 0);
                        fb_macro_log_json(json);
                    }
                }
                ps->last_anim = anim;
            }
        }
        else
        {
            ps->last_anim = -1;
        }
    }

    allowed = fb_macro_mode_allowed(playrecmode);

    /* Stop an active macro if gameplay/character went away. */
    if (ps->active >= 0)
    {
        const fb_macro_entry *ae = &fb_macros[ps->active];
        if (!allowed || !ent || !ent->exists || !fb_macro_character_matches(ae, ent))
        {
            if (fb_macro_test)
            {
                char json[400];
                const char *reason = !allowed ? "mode" :
                                     (!ent || !ent->exists) ? "no_entity" : "character";
                snprintf(json, sizeof(json),
                         "{\"event\":\"cancel\",\"engine\":\"%s\",\"player\":%d,\"macro\":%d,\"reason\":\"%s\"}",
                         OB_ENGINE_ID_STR, p + 1, ps->active, reason);
                fb_macro_log_json(json);
            }
            ps->active = -1;
            ps->synth_prev = 0;
        }
    }

    /* Trigger edge detection is always updated so a button held through a
     * menu/replay cannot fire on entering gameplay. */
    for (i = 0; i < fb_macro_count; i++)
    {
        fb_macro_entry *e = &fb_macros[i];
        int down;
        if (!e->used || e->player != p)
            continue;
        down = fb_macro_trigger_down(e, p);
        if (down && !e->trigger.prev_down)
        {
            if (allowed && ps->active < 0 && ent && ent->exists)
            {
                if (fb_macro_character_matches(e, ent))
                {
                    ps->active = i;
                    ps->step_index = 0;
                    ps->delay_left = e->steps[0].delay;
                    ps->in_step = 0;
                    ps->hold_left = 0;
                    ps->force_release = 0;
                    ps->synth_prev = 0;
                    ps->last_macro_index = i;
                    ps->last_step_index = 0;
                    if (fb_macro_test)
                    {
                        char name_esc[160], char_esc[128], trig_esc[160], model_esc[128], json[1000];
                        fb_macro_json_escape(e->name, name_esc, sizeof(name_esc));
                        fb_macro_json_escape(e->character, char_esc, sizeof(char_esc));
                        fb_macro_json_escape(e->trigger.text, trig_esc, sizeof(trig_esc));
                        fb_macro_json_escape(fb_macro_model_name(ent), model_esc, sizeof(model_esc));
                        snprintf(json, sizeof(json),
                                 "{\"event\":\"trigger\",\"engine\":\"%s\",\"player\":%d,"
                                 "\"macro\":%d,\"name\":\"%s\",\"character\":\"%s\","
                                 "\"model\":\"%s\",\"trigger\":\"%s\",\"steps\":%d,"
                                 "\"facing\":\"%s\"}",
                                 OB_ENGINE_ID_STR, p + 1, i, name_esc, char_esc,
                                 model_esc, trig_esc, e->step_count,
                                 ent->direction ? "right" : "left");
                        fb_macro_log_json(json);
                    }
                    break;
                }
                else if (fb_macro_test)
                {
                    char json[500];
                    fb_macro_json_escape(e->character, json, sizeof(json));
                    {
                        char msg[700];
                        snprintf(msg, sizeof(msg),
                                 "{\"event\":\"skip\",\"engine\":\"%s\",\"player\":%d,"
                                 "\"macro\":%d,\"reason\":\"character_mismatch\","
                                 "\"expected\":\"%s\",\"actual\":\"%s\"}",
                                 OB_ENGINE_ID_STR, p + 1, i, json,
                                 fb_macro_model_name(ent));
                        fb_macro_log_json(msg);
                    }
                }
            }
        }
        e->trigger.prev_down = down;
    }

    if (ps->active < 0)
        return;

    /* Play the active sequence. One step per frame by default; delay frames
     * inject neutral input, hold frames keep the step's keys held. */
    for (;;)
    {
        fb_macro_entry *e = &fb_macros[ps->active];
        fb_macro_step *step;
        entity *ent2 = pl->ent;
        uint64_t keys;
        uint64_t newk;
        char resolved[64];
        int facing_right = 1;

        if (!ent2 || !ent2->exists || ps->step_index >= e->step_count)
        {
            ps->active = -1;
            ps->synth_prev = 0;
            return;
        }
        step = &e->steps[ps->step_index];
        keys = fb_macro_resolve_step(step, ent2, &facing_right);
        fb_macro_mask_text(keys, resolved, sizeof(resolved));

        if (ps->delay_left > 0)
        {
            ps->delay_left--;
            if (fb_macro_test)
                fb_macro_log_inject(p, e, ps->step_index, step, facing_right,
                                    ps->synth_prev & 0, 0, "delay", resolved);
            fb_macro_apply_injected(pl, 0, &ps->synth_prev);
            return;
        }

        if (!ps->in_step)
        {
            if (keys != 0 && keys == ps->synth_prev && !ps->force_release)
            {
                /* Repeating the same keys needs a release frame so the engine
                 * sees another press edge for the next step. */
                ps->force_release = 1;
                fb_macro_apply_injected(pl, 0, &ps->synth_prev);
                if (fb_macro_test)
                    fb_macro_log_inject(p, e, ps->step_index, step, facing_right,
                                        keys, 0, "release", resolved);
                return;
            }
            ps->in_step = 1;
            ps->hold_left = step->hold;
            ps->force_release = 0;
            newk = keys & ~ps->synth_prev;
            ps->last_inject_frame = ps->pframe;
            ps->last_macro_index = ps->active;
            ps->last_step_index = ps->step_index;
            ps->last_facing = facing_right;
            fb_macro_apply_injected(pl, keys, &ps->synth_prev);
            if (fb_macro_test)
                fb_macro_log_inject(p, e, ps->step_index, step, facing_right,
                                    keys, newk, "inject", resolved);
            return;
        }

        if (ps->hold_left > 1)
        {
            ps->hold_left--;
            fb_macro_apply_injected(pl, keys, &ps->synth_prev);
            if (fb_macro_test)
                fb_macro_log_inject(p, e, ps->step_index, step, facing_right,
                                    keys, 0, "hold", resolved);
            return;
        }

        /* This step is done; move to the next one in the same frame so the
         * default cadence is one step per frame. */
        ps->step_index++;
        ps->in_step = 0;
        ps->force_release = 0;
        if (ps->step_index >= e->step_count)
        {
            int done_macro = ps->active;
            ps->active = -1;
            ps->synth_prev = 0;
            if (fb_macro_test)
            {
                char json[400];
                snprintf(json, sizeof(json),
                         "{\"event\":\"complete\",\"engine\":\"%s\",\"player\":%d,\"macro\":%d}",
                         OB_ENGINE_ID_STR, p + 1, done_macro);
                fb_macro_log_json(json);
            }
            /* Let normal input resume from this frame onward. */
            return;
        }
        ps->delay_left = e->steps[ps->step_index].delay;
        /* Loop: process the next step (or its delay) in this frame. */
    }
}

#endif
