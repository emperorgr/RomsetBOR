/*
 * FartsBOR - romsetbor_controls.ini parser (SDL independent).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "controls_ini.h"

const char *ob_action_name(int action)
{
    static const char *names[OB_ACTION_COUNT] = {
        "up", "down", "left", "right",
        "attack", "attack2", "attack3", "attack4",
        "jump", "special", "start", "screenshot", "exit"
    };
    if (action < 0 || action >= OB_ACTION_COUNT)
        return "?";
    return names[action];
}

static void str_lower(char *s)
{
    for (; *s; s++)
        *s = (char)tolower((unsigned char)*s);
}

static char *str_trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

int ob_controls_normalize_guid(const char *in, char *out, size_t out_size)
{
    size_t n = 0;

    if (!out || out_size == 0)
        return 0;
    out[0] = 0;
    if (!in)
        return 0;
    for (; *in && n + 1 < out_size; in++)
    {
        unsigned char c = (unsigned char)*in;
        if (isxdigit(c))
            out[n++] = (char)tolower(c);
    }
    out[n] = 0;
    return n != 0;
}

static int action_by_name(const char *name)
{
    int i;
    for (i = 0; i < OB_ACTION_COUNT; i++)
        if (!strcmp(name, ob_action_name(i)))
            return i;
    if (!strcmp(name, "fire1")) return OB_ACTION_ATTACK;
    if (!strcmp(name, "fire2")) return OB_ACTION_ATTACK2;
    if (!strcmp(name, "fire3")) return OB_ACTION_ATTACK3;
    if (!strcmp(name, "fire4")) return OB_ACTION_ATTACK4;
    if (!strcmp(name, "fire5")) return OB_ACTION_JUMP;
    if (!strcmp(name, "fire6")) return OB_ACTION_SPECIAL;
    if (!strcmp(name, "menu")) return OB_ACTION_START;
    if (!strcmp(name, "select")) return OB_ACTION_START;
    if (!strcmp(name, "shot")) return OB_ACTION_SCREENSHOT;
    if (!strcmp(name, "exit_game") || !strcmp(name, "quit")) return OB_ACTION_EXIT;
    return -1;
}

static int gc_button_by_name(const char *name)
{
    static const struct { const char *name; int id; } table[] = {
        { "a", 0 }, { "b", 1 }, { "x", 2 }, { "y", 3 },
        { "back", 4 }, { "select", 4 }, { "guide", 5 },
        { "start", 6 }, { "menu", 6 },
        { "leftstick", 7 }, { "l3", 7 },
        { "rightstick", 8 }, { "r3", 8 },
        { "leftshoulder", 9 }, { "lb", 9 }, { "l1", 9 },
        { "rightshoulder", 10 }, { "rb", 10 }, { "r1", 10 },
        { "dpup", 11 }, { "up", 11 },
        { "dpdown", 12 }, { "down", 12 },
        { "dpleft", 13 }, { "left", 13 },
        { "dpright", 14 }, { "right", 14 },
        { NULL, 0 }
    };
    int i;
    for (i = 0; table[i].name; i++)
        if (!strcmp(name, table[i].name))
            return table[i].id;
    return -1;
}

static int gc_axis_by_name(const char *name)
{
    static const struct { const char *name; int id; } table[] = {
        { "leftx", 0 }, { "lx", 0 },
        { "lefty", 1 }, { "ly", 1 },
        { "rightx", 2 }, { "rx", 2 },
        { "righty", 3 }, { "ry", 3 },
        { "triggerleft", 4 }, { "lefttrigger", 4 }, { "lt", 4 }, { "l2", 4 },
        { "triggerright", 5 }, { "righttrigger", 5 }, { "rt", 5 }, { "r2", 5 },
        { NULL, 0 }
    };
    int i;
    for (i = 0; table[i].name; i++)
        if (!strcmp(name, table[i].name))
            return table[i].id;
    return -1;
}

static int hat_dir_by_name(const char *name)
{
    /* SDL_HAT_* values */
    if (!strcmp(name, "up")) return 1;
    if (!strcmp(name, "right")) return 2;
    if (!strcmp(name, "down")) return 4;
    if (!strcmp(name, "left")) return 8;
    if (!strcmp(name, "upright")) return 3;
    if (!strcmp(name, "downright")) return 6;
    if (!strcmp(name, "downleft")) return 12;
    if (!strcmp(name, "upleft")) return 9;
    return 0;
}

static int parse_int(const char *s, int *out)
{
    char *end = NULL;
    long v;

    if (!s || !*s)
        return 0;
    v = strtol(s, &end, 10);
    if (end == s)
        return 0;
    while (end && *end && isspace((unsigned char)*end))
        end++;
    if (end && *end)
        return 0;
    *out = (int)v;
    return 1;
}

int ob_controls_parse_binding(const char *text, ob_binding *out)
{
    char buf[128];
    char *s, *colon, *arg;
    size_t n;

    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (!text)
        return 0;

    snprintf(buf, sizeof(buf), "%s", text);
    s = str_trim(buf);
    if (!*s || !strcmp(s, "none") || !strcmp(s, "-"))
        return 1; /* OB_BIND_NONE */

    /* a trailing +/- after a raw/GC axis */
    n = strlen(s);

    if (!strncmp(s, "key:", 4) || !strncmp(s, "k:", 2))
    {
        arg = s + (s[0] == 'k' ? 2 : 4);
        arg = str_trim(arg);
        if (!*arg)
            return 0;
        out->type = OB_BIND_KEY;
        snprintf(out->text, sizeof(out->text), "%s", arg);
        return 1;
    }

    if (!strncmp(s, "js:", 3))
        s += 3;

    colon = strchr(s, ':');
    if (!colon)
        return 0;
    *colon = 0;
    arg = str_trim(colon + 1);
    s = str_trim(s);
    str_lower(s);

    if (!strcmp(s, "gc") || !strcmp(s, "pad") || !strcmp(s, "controller"))
    {
        int axis;
        char *suffix = arg + strlen(arg);
        int dir = 0;

        if (suffix > arg && (suffix[-1] == '+' || suffix[-1] == '-'))
        {
            dir = suffix[-1] == '+' ? 1 : -1;
            *--suffix = 0;
        }
        str_lower(arg);
        axis = gc_axis_by_name(arg);
        if (axis >= 0)
        {
            out->type = OB_BIND_GC_AXIS;
            out->index = axis;
            out->dir = dir ? dir : 1;
            return 1;
        }
        if (dir)
            return 0;
        axis = gc_button_by_name(arg);
        if (axis >= 0)
        {
            out->type = OB_BIND_GC_BUTTON;
            out->index = axis;
            return 1;
        }
        return 0;
    }

    if (!strcmp(s, "button") || !strcmp(s, "btn") || !strcmp(s, "b"))
    {
        int v;
        if (!parse_int(arg, &v) || v < 0)
            return 0;
        out->type = OB_BIND_JS_BUTTON;
        out->index = v;
        return 1;
    }

    if (!strcmp(s, "axis") || !strcmp(s, "a"))
    {
        int v, dir = 1;
        char *suffix = arg + strlen(arg);
        if (suffix > arg && (suffix[-1] == '+' || suffix[-1] == '-'))
        {
            dir = suffix[-1] == '+' ? 1 : -1;
            *--suffix = 0;
        }
        if (!parse_int(arg, &v) || v < 0)
            return 0;
        out->type = OB_BIND_JS_AXIS;
        out->index = v;
        out->dir = dir;
        return 1;
    }

    if (!strcmp(s, "hat") || !strcmp(s, "h"))
    {
        char *second = strchr(arg, ':');
        int v;
        if (!second)
            return 0;
        *second++ = 0;
        if (!parse_int(arg, &v) || v < 0)
            return 0;
        second = str_trim(second);
        str_lower(second);
        v = hat_dir_by_name(second);
        if (!v)
            return 0;
        out->type = OB_BIND_JS_HAT;
        out->index = atoi(arg);
        out->dir = v;
        return 1;
    }

    return 0;
}

static int add_action_bindings(ob_action_binding *dst, const char *value, int combo)
{
    char buf[512];
    char *p, *tok;
    int count = 0;

    snprintf(buf, sizeof(buf), "%.*s", (int)sizeof(buf) - 1, value);
    p = buf;
    while (p && *p)
    {
        ob_binding b;
        tok = p;
        p = strpbrk(p, combo ? "+|," : "|,");
        if (p)
            *p++ = 0;
        tok = str_trim(tok);
        if (!*tok || !strcmp(tok, "none"))
            continue;
        if (count >= OB_CTRL_MAX_BINDINGS)
            break;
        if (!ob_controls_parse_binding(tok, &b))
            return 0;
        if (b.type != OB_BIND_NONE)
            dst->bind[count++] = b;
    }
    dst->count = count;
    return 1;
}

static int add_trigger(ob_action_binding *dst, const char *value)
{
    return add_action_bindings(dst, value, 0);
}

static int add_macro_sequence(ob_macro *m, const char *value)
{
    char buf[512];
    char *p;

    snprintf(buf, sizeof(buf), "%.*s", (int)sizeof(buf) - 1, value);
    p = buf;
    while (p && *p)
    {
        char *item;
        char *at;
        char *colon;
        int action, start = -1, hold = 2;
        ob_macro_step *step;

        item = p;
        p = strchr(p, ',');
        if (p)
            *p++ = 0;
        item = str_trim(item);
        if (!*item)
            continue;
        if (m->step_count >= OB_CTRL_MAX_MACRO_STEPS)
            return 0;

        at = strchr(item, '@');
        if (at)
        {
            *at++ = 0;
            at = str_trim(at);
            colon = strchr(at, ':');
            if (colon)
            {
                *colon++ = 0;
                hold = atoi(colon);
            }
            start = atoi(at);
        }
        item = str_trim(item);
        str_lower(item);
        action = action_by_name(item);
        if (action < 0)
            return 0;
        if (hold <= 0)
            hold = 1;
        if (start < 0)
            start = m->step_count ? (m->step[m->step_count - 1].start +
                                     m->step[m->step_count - 1].hold) : 0;

        step = &m->step[m->step_count++];
        step->action = action;
        step->start = start;
        step->hold = hold;
    }
    return 1;
}

static void default_player(ob_player_controls *p)
{
    memset(p, 0, sizeof(*p));
    p->deadzone = -1;
    p->analog_dpad = -1;
}

void ob_controls_init(ob_controls *cfg)
{
    int i;
    if (!cfg)
        return;
    memset(cfg, 0, sizeof(*cfg));
    for (i = 0; i < OB_CTRL_MAX_PLAYERS; i++)
        default_player(&cfg->player[i]);
}

static int parse_player_line(ob_player_controls *p, const char *key,
                             const char *value)
{
    int action = action_by_name(key);
    int v;

    if (action >= 0)
    {
        if (!add_action_bindings(&p->action[action], value, action == OB_ACTION_EXIT))
            return 0;
        if (p->action[action].count)
            p->has_mapping = 1;
        return 1;
    }
    if (!strcmp(key, "guid"))
    {
        char norm[40];
        if (ob_controls_normalize_guid(value, norm, sizeof(norm)))
        {
            snprintf(p->guid, sizeof(p->guid), "%s", norm);
            p->has_guid = 1;
        }
        return 1;
    }
    if (!strcmp(key, "name"))
    {
        snprintf(p->name, sizeof(p->name), "%.*s", (int)sizeof(p->name) - 1, value);
        return 1;
    }
    if (!strcmp(key, "deadzone"))
    {
        char buf[64];
        size_t n;
        snprintf(buf, sizeof(buf), "%.*s", (int)sizeof(buf) - 1, value);
        n = strlen(buf);
        if (n && buf[n - 1] == '%')
        {
            buf[n - 1] = 0;
            if (parse_int(buf, &v))
            {
                if (v < 0) v = 0;
                if (v > 100) v = 100;
                p->deadzone = v * 32767 / 100;
            }
        }
        else if (parse_int(buf, &v))
        {
            if (v < 0) v = 0;
            if (v > 32767) v = 32767;
            p->deadzone = v;
        }
        return 1;
    }
    if (!strcmp(key, "fast_forward") || !strcmp(key, "fastforward") ||
        !strcmp(key, "ff"))
    {
        if (!add_action_bindings(&p->fast_forward, value, 0))
            return 0;
        return 1;
    }
    if (!strcmp(key, "analog_dpad") || !strcmp(key, "analog-as-dpad") ||
        !strcmp(key, "analogdpad") || !strcmp(key, "analog"))
    {
        if (!strcmp(value, "1") || !strcmp(value, "on") ||
            !strcmp(value, "yes") || !strcmp(value, "true") ||
            !strcmp(value, "enabled"))
            p->analog_dpad = 1;
        else if (!strcmp(value, "0") || !strcmp(value, "off") ||
                 !strcmp(value, "no") || !strcmp(value, "false") ||
                 !strcmp(value, "disabled"))
            p->analog_dpad = 0;
        return 1;
    }
    if (!strncmp(key, "macro", 5) && isdigit((unsigned char)key[5]))
    {
        int idx = atoi(key + 5);
        const char *q = key + 5;
        ob_macro *m;

        while (isdigit((unsigned char)*q))
            q++;
        if (idx < 1 || idx > OB_CTRL_MAX_MACROS)
            return 1;
        m = &p->macro[idx - 1];
        if (!strcmp(q, "_trigger"))
        {
            if (!add_trigger(&m->trigger, value))
                return 0;
            if (m->trigger.count)
                m->used = 1;
            return 1;
        }
        if (!strcmp(q, "_sequence"))
        {
            m->step_count = 0;
            if (!add_macro_sequence(m, value))
                return 0;
            if (m->step_count)
                m->used = 1;
            return 1;
        }
        if (!strcmp(q, "_name"))
        {
            snprintf(m->name, sizeof(m->name), "%.*s", (int)sizeof(m->name) - 1, value);
            return 1;
        }
        return 1;
    }

    return 1; /* unknown keys are ignored */
}

static int parse_section_name(const char *name, int *player)
{
    char buf[64];
    char *p;
    int n;

    snprintf(buf, sizeof(buf), "%s", name);
    str_lower(buf);
    p = buf;
    if (*p == 'p' && isdigit((unsigned char)p[1]))
        p++;
    else if (!strncmp(p, "player", 6))
        p += 6;
    else
        return 0;
    if (!isdigit((unsigned char)*p))
        return 0;
    n = atoi(p);
    if (n < 1 || n > OB_CTRL_MAX_PLAYERS)
        return 0;
    *player = n - 1;
    return 1;
}

int ob_controls_load(ob_controls *cfg, const char *path)
{
    FILE *f;
    char line[1024];
    int player = -1;
    unsigned lineno = 0;

    if (!cfg)
        return 0;
    ob_controls_init(cfg);
    if (!path || !*path)
        return 0;
    snprintf(cfg->path, sizeof(cfg->path), "%s", path);

    f = fopen(path, "rb");
    if (!f)
    {
        snprintf(cfg->error, sizeof(cfg->error), "cannot open %s", path);
        return 0;
    }

    while (fgets(line, sizeof(line), f))
    {
        char *s;
        char *eq;
        char key[128], value[768];

        lineno++;
        s = line;
        if (lineno == 1 && (unsigned char)s[0] == 0xEF &&
            (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;
        s = str_trim(s);
        if (!*s || *s == '#' || *s == ';' || (s[0] == '/' && s[1] == '/'))
            continue;
        {
            char *hash = strchr(s, '#');
            char *semi = strchr(s, ';');
            if (hash) *hash = 0;
            if (semi && (!hash || semi < hash)) *semi = 0;
            s = str_trim(s);
            if (!*s)
                continue;
        }
        if (*s == '[')
        {
            char *end = strchr(s, ']');
            int p;
            if (end)
                *end = 0;
            s = str_trim(s + 1);
            player = -1;
            if (parse_section_name(s, &p))
                player = p;
            continue;
        }
        eq = strchr(s, '=');
        if (!eq)
            continue;
        *eq = 0;
        snprintf(key, sizeof(key), "%s", str_trim(s));
        snprintf(value, sizeof(value), "%s", str_trim(eq + 1));
        str_lower(key);
        str_lower(value); /* values such as "on"/"off"; name/key keep case below */
        if (player < 0)
            continue;
        /* Recover case for quoted/name/key values: the lower-cased value is
         * only used for enumerated keywords; the parser itself compares
         * case-insensitively for those. Names/keys are copied from the
         * original line for the few keys that need them. */
        if (!strcmp(key, "name") ||
            (!strncmp(key, "macro", 5) && strstr(key, "_name")))
        {
            char *orig = str_trim(eq + 1);
            char *hash = strchr(orig, '#');
            char *semi = strchr(orig, ';');
            if (hash) *hash = 0;
            if (semi && (!hash || semi < hash)) *semi = 0;
            snprintf(value, sizeof(value), "%s", str_trim(orig));
        }
        else if (!strcmp(key, "guid"))
        {
            char *orig = str_trim(eq + 1);
            char *hash = strchr(orig, '#');
            char *semi = strchr(orig, ';');
            if (hash) *hash = 0;
            if (semi && (!hash || semi < hash)) *semi = 0;
            snprintf(value, sizeof(value), "%s", str_trim(orig));
        }
        else
        {
            /* key bindings: key:<name> keeps its case (SDL key names) */
            char *orig = str_trim(eq + 1);
            char *hash = strchr(orig, '#');
            char *semi = strchr(orig, ';');
            if (hash) *hash = 0;
            if (semi && (!hash || semi < hash)) *semi = 0;
            if (strstr(orig, "key:") || strstr(orig, "k:") || strstr(orig, "KEY:"))
                snprintf(value, sizeof(value), "%s", str_trim(orig));
        }
        if (!parse_player_line(&cfg->player[player], key, value))
        {
            snprintf(cfg->error, sizeof(cfg->error),
                     "%s:%u: invalid value for '%s'", path, lineno, key);
            fclose(f);
            return 0;
        }
    }

    fclose(f);
    cfg->loaded = 1;
    return 1;
}
