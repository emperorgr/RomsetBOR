/*
 * Gamepad shortcuts (docs/gamepad-shortcuts.md).
 *
 * A shortcut is one control, or "modifier + control" (modifier: Back/Select by
 * default). While the modifier is held no other button reaches the game. The
 * modifier itself is held back and, if nothing else was pressed with it, is
 * given to the game as a short press when released.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "hotkeys.h"
#include "menu_theme.h"
#include "input.h"
#include "save_choice.h"

#define JS_BUTTONS 64
#define JS_HATS    4
#define JS_AXES    16
#define MAX_CONTROLS (JS_BUTTONS + JS_HATS * 4 + JS_AXES * 2)
#define MAX_PADS 32
#define MAX_SETTINGS 512
#define PULSE_FRAMES 4
#define PRESS_AXIS 16000
#define CAPTURE_MS 8000
#define CANCEL_HOLD_MS 1200

typedef struct
{
    int type, index, dir;
} control_t;

typedef struct
{
    int combo;          /* needs the modifier */
    control_t c;        /* c.type == HK_NONE: not mapped */
} mapping_t;

typedef struct
{
    const char *key;    /* config name */
    const char *label;
    const char *kbd;
    int hold_ms;        /* 0: fires when pressed */
    int held;           /* 1: active as long as it is down */
    const char *def_gc, *def_js;
} function_t;

static const function_t functions[HK_COUNT] = {
    { "menu",          "Menu",             "F1",   0, 0, "mod+gc:x",             "mod+button:0" },
    { "inputs",        "Input strip",      "F2",   0, 0, "mod+gc:dpdown",        "mod+hat:0:down" },
    { "shader_next",   "Next shader",      "F3",   0, 0, "mod+gc:y",             "mod+button:3" },
    { "shader_toggle", "Shader on/off",    "F4",   0, 0, "mod+gc:b",             "mod+button:1" },
    { "save_state",    "Save state",       "F5",   0, 0, "mod+gc:rightshoulder", "mod+button:5" },
    { "next_slot",     "Next slot",        "F6",   0, 0, "mod+gc:dpright",       "mod+hat:0:right" },
    { "load_state",    "Load state",       "F7", 600, 0, "mod+gc:leftshoulder",  "mod+button:4" },
    { "record",        "Record video",     "F9",   0, 0, "mod+gc:leftstick",     "mod+button:10" },
    { "fullscreen",    "Fullscreen",       "F11",  0, 0, "mod+gc:dpup",          "mod+hat:0:up" },
    { "screenshot",    "Screenshot",       "F12",  0, 0, "mod+gc:rightstick",    "mod+button:11" },
    { "fast_forward",  "Fast-forward",     "Tab",  0, 1, "mod+gc:righttrigger+", "mod+button:7" },
    { "rewind",        "Rewind",           "Bksp", 0, 1, "mod+gc:lefttrigger+",  "mod+button:6" },
    { "quit",          "Quit",             "Esc", 1500, 0, "mod+gc:start",       "mod+button:9" },
};

/* ------------------------------------------------------------ the controls */

/* a control as a number 0..MAX_CONTROLS-1, -1 if it does not fit */
static int control_slot(int type, int index, int dir)
{
    switch (type)
    {
    case HK_GC_BUTTON:
        return index >= 0 && index < JS_BUTTONS ? index : -1;
    case HK_GC_AXIS:
    case HK_JS_AXIS:
        return index >= 0 && index < JS_AXES ? JS_BUTTONS + JS_HATS * 4 + index * 2 + (dir < 0) : -1;
    case HK_JS_BUTTON:
        return index >= 0 && index < JS_BUTTONS ? index : -1;
    case HK_JS_HAT:
        if (index < 0 || index >= JS_HATS)
            return -1;
        return JS_BUTTONS + index * 4 +
               (dir == SDL_HAT_UP ? 0 : dir == SDL_HAT_RIGHT ? 1 : dir == SDL_HAT_DOWN ? 2 : 3);
    default:
        return -1;
    }
}

static control_t slot_control(int is_gc, int slot)
{
    control_t c = { HK_NONE, 0, 1 };
    static const int hat[4] = { SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT };
    if (slot < JS_BUTTONS)
    {
        c.type = is_gc ? HK_GC_BUTTON : HK_JS_BUTTON;
        c.index = slot;
    }
    else if (slot < JS_BUTTONS + JS_HATS * 4)
    {
        c.type = HK_JS_HAT;
        c.index = (slot - JS_BUTTONS) / 4;
        c.dir = hat[(slot - JS_BUTTONS) % 4];
    }
    else
    {
        c.type = is_gc ? HK_GC_AXIS : HK_JS_AXIS;
        c.index = (slot - JS_BUTTONS - JS_HATS * 4) / 2;
        c.dir = (slot - JS_BUTTONS - JS_HATS * 4) % 2 ? -1 : 1;
    }
    return c;
}

static int same_control(control_t a, control_t b)
{
    return a.type != HK_NONE && a.type == b.type && a.index == b.index &&
           (a.type == HK_GC_BUTTON || a.type == HK_JS_BUTTON || a.dir == b.dir);
}

static int control_is_gc(control_t c)
{
    return c.type == HK_GC_BUTTON || c.type == HK_GC_AXIS;
}

/* "gc:a", "gc:lefttrigger+", "button:3", "axis:2-", "hat:0:up" */
static int parse_control(const char *s, control_t *c)
{
    char name[32], dir[8];
    char *end;
    size_t n;
    long v;

    memset(c, 0, sizeof(*c));
    c->dir = 1;
    if (!strncmp(s, "gc:", 3))
    {
        int b, a;
        n = strlen(s + 3);
        if (!n || n >= sizeof(name))
            return 0;
        strcpy(name, s + 3);
        b = SDL_GameControllerGetButtonFromString(name);
        if (b != SDL_CONTROLLER_BUTTON_INVALID && name[n - 1] != '+' && name[n - 1] != '-')
        {
            c->type = HK_GC_BUTTON;
            c->index = b;
            return 1;
        }
        if (name[n - 1] == '+' || name[n - 1] == '-')
        {
            c->dir = name[n - 1] == '-' ? -1 : 1;
            name[n - 1] = 0;
        }
        a = SDL_GameControllerGetAxisFromString(name);
        if (a == SDL_CONTROLLER_AXIS_INVALID)
            return 0;
        c->type = HK_GC_AXIS;
        c->index = a;
        return 1;
    }
    if (!strncmp(s, "button:", 7) && isdigit((unsigned char)s[7]))
    {
        v = strtol(s + 7, &end, 10);
        if (*end || v >= JS_BUTTONS)
            return 0;
        c->type = HK_JS_BUTTON;
        c->index = (int)v;
        return 1;
    }
    if (!strncmp(s, "axis:", 5) && isdigit((unsigned char)s[5]))
    {
        v = strtol(s + 5, &end, 10);
        if (v >= JS_AXES || (*end != '+' && *end != '-') || end[1])
            return 0;
        c->type = HK_JS_AXIS;
        c->index = (int)v;
        c->dir = *end == '-' ? -1 : 1;
        return 1;
    }
    if (!strncmp(s, "hat:", 4) && isdigit((unsigned char)s[4]))
    {
        v = strtol(s + 4, &end, 10);
        if (v >= JS_HATS || *end != ':' || strlen(end + 1) >= sizeof(dir))
            return 0;
        strcpy(dir, end + 1);
        c->type = HK_JS_HAT;
        c->index = (int)v;
        c->dir = !strcmp(dir, "up") ? SDL_HAT_UP : !strcmp(dir, "down") ? SDL_HAT_DOWN :
                 !strcmp(dir, "left") ? SDL_HAT_LEFT : !strcmp(dir, "right") ? SDL_HAT_RIGHT : 0;
        return c->dir != 0;
    }
    return 0;
}

/* "none", a control, or "mod+" and a control */
static int parse_mapping(const char *s, mapping_t *m)
{
    memset(m, 0, sizeof(*m));
    if (!strcmp(s, "none"))
        return 1;
    if (!strncmp(s, "mod+", 4))
    {
        m->combo = 1;
        s += 4;
    }
    return parse_control(s, &m->c);
}

static void format_mapping(const mapping_t *m, char *out, size_t size)
{
    control_t c = m->c;
    const char *mod = m->combo ? "mod+" : "";
    const char *name;

    switch (c.type)
    {
    case HK_GC_BUTTON:
        name = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)c.index);
        snprintf(out, size, "%sgc:%s", mod, name ? name : "?");
        break;
    case HK_GC_AXIS:
        name = SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)c.index);
        snprintf(out, size, "%sgc:%s%c", mod, name ? name : "?", c.dir < 0 ? '-' : '+');
        break;
    case HK_JS_BUTTON:
        snprintf(out, size, "%sbutton:%d", mod, c.index);
        break;
    case HK_JS_AXIS:
        snprintf(out, size, "%saxis:%d%c", mod, c.index, c.dir < 0 ? '-' : '+');
        break;
    case HK_JS_HAT:
        snprintf(out, size, "%shat:%d:%s", mod, c.index,
                 c.dir == SDL_HAT_UP ? "up" : c.dir == SDL_HAT_DOWN ? "down" :
                 c.dir == SDL_HAT_LEFT ? "left" : "right");
        break;
    default:
        snprintf(out, size, "none");
    }
}

/* the name shown on screen */
static void control_label(control_t c, char *out, size_t size)
{
    static const char *const gc[] = {
        "A", "B", "X", "Y", "Back", "Guide", "Start", "LS click", "RS click", "LB", "RB",
        "D-Up", "D-Down", "D-Left", "D-Right", "Misc", "Paddle 1", "Paddle 2", "Paddle 3",
        "Paddle 4", "Touchpad"
    };
    static const char *const stick[] = { "LStick X", "LStick Y", "RStick X", "RStick Y", "LT", "RT" };

    if (c.type == HK_GC_BUTTON && c.index >= 0 && c.index < (int)(sizeof(gc) / sizeof(gc[0])))
        snprintf(out, size, "%s", gc[c.index]);
    else if (c.type == HK_GC_AXIS && c.index >= 0 && c.index < 6)
    {
        if (c.index >= 4)
            snprintf(out, size, "%s", stick[c.index]);
        else
            snprintf(out, size, "%s%c", stick[c.index], c.dir < 0 ? '-' : '+');
    }
    else if (c.type == HK_JS_BUTTON || c.type == HK_GC_BUTTON)
        snprintf(out, size, "Button %d", c.index);
    else if (c.type == HK_JS_AXIS)
        snprintf(out, size, "Axis %d%c", c.index, c.dir < 0 ? '-' : '+');
    else if (c.type == HK_JS_HAT)
        snprintf(out, size, "Hat %s", c.dir == SDL_HAT_UP ? "Up" : c.dir == SDL_HAT_DOWN ? "Down" :
                 c.dir == SDL_HAT_LEFT ? "Left" : "Right");
    else
        snprintf(out, size, "?");
}

/* ----------------------------------------------------------------- settings */

typedef struct
{
    char guid[40];      /* "" = all controllers */
    int function;       /* HK_* or -1 for the modifier */
    mapping_t m;
} setting_t;

static setting_t settings[MAX_SETTINGS];
static int setting_count;
static char config_file[1200];
static int enabled = 1;

void hk_config_path(const char *path)
{
    snprintf(config_file, sizeof(config_file), "%s", path ? path : "");
}

void hk_set_enabled(int on)
{
    enabled = on;
}

static void setting_put(const char *guid, int function, mapping_t m)
{
    int i;
    for (i = 0; i < setting_count; i++)
        if (settings[i].function == function && !strcmp(settings[i].guid, guid))
            break;
    if (i == setting_count)
    {
        if (setting_count >= MAX_SETTINGS)
            return;
        setting_count++;
        snprintf(settings[i].guid, sizeof(settings[i].guid), "%s", guid);
        settings[i].function = function;
    }
    settings[i].m = m;
}

static const setting_t *setting_get(const char *guid, int function)
{
    int i;
    for (i = 0; i < setting_count; i++)
        if (settings[i].function == function && !strcmp(settings[i].guid, guid))
            return &settings[i];
    return NULL;
}

/* "pad_<function>" or "pad_<32 hex>_<function>"; function may be "modifier" */
void hk_config_set(const char *key, const char *value)
{
    char guid[40] = "", low[64];
    mapping_t m;
    size_t i;
    int f;

    if (strncmp(key, "pad_", 4))
        return;
    key += 4;
    for (i = 0; i < 32 && isxdigit((unsigned char)key[i]); i++)
        guid[i] = (char)tolower((unsigned char)key[i]);
    if (i == 32 && key[32] == '_')
        key += 33;
    else
        i = 0;
    guid[i] = 0;

    for (f = 0; f < HK_COUNT; f++)
        if (!strcmp(key, functions[f].key))
            break;
    if (f == HK_COUNT)
    {
        if (strcmp(key, "modifier"))
        {
            fprintf(stderr, "[RomsetBOR] unknown gamepad shortcut name 'pad_%s' ignored\n", key);
            return;
        }
        f = -1;
    }
    for (i = 0; value[i] && i + 1 < sizeof(low); i++)
        low[i] = (char)tolower((unsigned char)value[i]);
    low[i] = 0;
    if (value[i] || !parse_mapping(low, &m) || (f < 0 && m.combo))
    {
        fprintf(stderr, "[RomsetBOR] gamepad shortcut 'pad_%s': cannot use '%.40s', keeping the default\n",
                key, value);
        return;
    }
    setting_put(guid, f, m);
}

/* this pad type, else all pads (when made for this kind of pad), else built in */
static mapping_t resolve(const char *guid, int is_gc, int function)
{
    const setting_t *s = guid[0] ? setting_get(guid, function) : NULL;
    mapping_t m;

    if (!s)
        s = setting_get("", function);
    if (s && (s->m.c.type == HK_NONE || control_is_gc(s->m.c) == is_gc))
        return s->m;
    if (function < 0)
        parse_mapping(is_gc ? "gc:back" : "button:8", &m);
    else
        parse_mapping(is_gc ? functions[function].def_gc : functions[function].def_js, &m);
    return m;
}

/* ------------------------------------------------------------- pads, state */

typedef struct
{
    int used, seen;
    SDL_JoystickID id;
    SDL_GameController *gc;
    SDL_Joystick *joy;
    int is_gc;
    char guid[40], name[256];
    unsigned char down[MAX_CONTROLS];
    unsigned char consumed[MAX_CONTROLS];   /* hidden until released */
    int fn_of[MAX_CONTROLS];                /* function held by this control, +1 */
    Uint32 since[MAX_CONTROLS];
    int fired[MAX_CONTROLS];
    int mod_slot;           /* -1: no modifier in use */
    int mod_used;           /* something else was pressed with it */
    int pulse;              /* frames the game still sees the modifier */
} pad_t;

static pad_t pads[MAX_PADS];
static unsigned pressed_mask, held_mask, nav_mask;
static const char *hold_hint;
static int last_pad = -1;           /* pad that was used last */
static Uint32 nav_repeat_at;
static unsigned nav_held;

static int read_slot(const pad_t *p, int slot)
{
    control_t c = slot_control(p->is_gc, slot);
    switch (c.type)
    {
    case HK_GC_BUTTON:
        return c.index < SDL_CONTROLLER_BUTTON_MAX &&
               SDL_GameControllerGetButton(p->gc, (SDL_GameControllerButton)c.index);
    case HK_GC_AXIS:
        return c.index < SDL_CONTROLLER_AXIS_MAX && (c.index < 4 || c.dir > 0) &&
               (int)SDL_GameControllerGetAxis(p->gc, (SDL_GameControllerAxis)c.index) * c.dir > PRESS_AXIS;
    case HK_JS_BUTTON:
        return c.index < SDL_JoystickNumButtons(p->joy) && SDL_JoystickGetButton(p->joy, c.index);
    case HK_JS_HAT:
        return !p->is_gc && c.index < SDL_JoystickNumHats(p->joy) &&
               (SDL_JoystickGetHat(p->joy, c.index) & c.dir) != 0;
    case HK_JS_AXIS:
        return c.index < SDL_JoystickNumAxes(p->joy) &&
               (int)SDL_JoystickGetAxis(p->joy, c.index) * c.dir > PRESS_AXIS;
    default:
        return 0;
    }
}

static int has_combo(const pad_t *p)
{
    int f;
    for (f = 0; f < HK_COUNT; f++)
    {
        mapping_t m = resolve(p->guid, p->is_gc, f);
        if (m.c.type != HK_NONE && m.combo)
            return 1;
    }
    return 0;
}

static int modifier_slot(const pad_t *p)
{
    mapping_t m = resolve(p->guid, p->is_gc, -1);
    if (m.c.type == HK_NONE || !has_combo(p))
        return -1;
    return control_slot(m.c.type, m.c.index, m.c.dir);
}

/* Matches the pad list against what input.c has open. */
static void sync_pads(void)
{
    int i, k;

    for (k = 0; k < MAX_PADS; k++)
        pads[k].seen = 0;
    for (i = 0; i < ob_input_device_count(); i++)
    {
        const ob_pad_info *info = ob_input_device(i);
        SDL_GameController *gc = NULL;
        SDL_Joystick *joy = NULL;
        SDL_JoystickID id;
        pad_t *p = NULL;

        if (!info || info->duplicate_of >= 0 || !ob_input_device_handles(i, &gc, &joy) || !joy)
            continue;
        id = SDL_JoystickInstanceID(joy);
        for (k = 0; k < MAX_PADS; k++)
            if (pads[k].used && pads[k].id == id)
                p = &pads[k];
        if (!p)
        {
            for (k = 0; k < MAX_PADS && !p; k++)
                if (!pads[k].used)
                    p = &pads[k];
            if (!p)
                break;
            memset(p, 0, sizeof(*p));
            p->used = 1;
            p->id = id;
            p->gc = gc;
            p->joy = joy;
            p->is_gc = gc != NULL;
            snprintf(p->guid, sizeof(p->guid), "%s", info->guid);
            snprintf(p->name, sizeof(p->name), "%s", info->name);
            /* what is already held when a pad appears does nothing */
            for (k = 0; k < MAX_CONTROLS; k++)
                if (read_slot(p, k))
                {
                    p->down[k] = p->consumed[k] = 1;
                    p->mod_used = 1;
                }
        }
        p->gc = gc;
        p->joy = joy;
        p->seen = 1;
    }
    for (k = 0; k < MAX_PADS; k++)
        if (pads[k].used && !pads[k].seen)
        {
            pads[k].used = 0;       /* unplugged: nothing stays pressed */
            if (last_pad == k)
                last_pad = -1;
        }
}

void hk_latch(void)
{
    int k, s;
    for (k = 0; k < MAX_PADS; k++)
    {
        if (!pads[k].used)
            continue;
        for (s = 0; s < MAX_CONTROLS; s++)
            if (pads[k].down[s])
            {
                pads[k].consumed[s] = 1;
                pads[k].mod_used = 1;
            }
        pads[k].pulse = 0;
    }
}

static unsigned nav_of(const pad_t *p, int slot)
{
    control_t c = slot_control(p->is_gc, slot);
    if (c.type == HK_GC_BUTTON)
        switch (c.index)
        {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:    return HK_NAV_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  return HK_NAV_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  return HK_NAV_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return HK_NAV_RIGHT;
        case SDL_CONTROLLER_BUTTON_A:          return HK_NAV_OK;
        case SDL_CONTROLLER_BUTTON_B:          return HK_NAV_BACK;
        case SDL_CONTROLLER_BUTTON_X:          return HK_NAV_CLEAR;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return HK_NAV_TAB_PREV;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return HK_NAV_TAB_NEXT;
        case SDL_CONTROLLER_BUTTON_START:      return HK_NAV_CLOSE;
        default: return 0;
        }
    if (c.type == HK_JS_BUTTON)
        return c.index == 0 ? HK_NAV_OK : c.index == 1 ? HK_NAV_BACK : c.index == 2 ? HK_NAV_CLEAR :
               c.index == 4 ? HK_NAV_TAB_PREV : c.index == 5 ? HK_NAV_TAB_NEXT :
               c.index == 9 ? HK_NAV_CLOSE : 0;
    if (c.type == HK_JS_HAT)
        return c.dir == SDL_HAT_UP ? HK_NAV_UP : c.dir == SDL_HAT_DOWN ? HK_NAV_DOWN :
               c.dir == SDL_HAT_LEFT ? HK_NAV_LEFT : HK_NAV_RIGHT;
    /* triggers page the move list (Up/Down and PgUp/PgDn stay as they are) */
    if (c.type == HK_GC_AXIS && c.index == SDL_CONTROLLER_AXIS_TRIGGERLEFT)
        return HK_NAV_PAGEUP;
    if (c.type == HK_GC_AXIS && c.index == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
        return HK_NAV_PAGEDOWN;
    if ((c.type == HK_GC_AXIS || c.type == HK_JS_AXIS) && c.index < 2)
        return c.index == 1 ? (c.dir < 0 ? HK_NAV_UP : HK_NAV_DOWN)
                            : (c.dir < 0 ? HK_NAV_LEFT : HK_NAV_RIGHT);
    return 0;
}

static void capture_update(Uint32 now);
static int capturing;

void hk_update(int menu_open)
{
    Uint32 now = SDL_GetTicks();
    unsigned nav_now = 0;
    int k, s, f;

    pressed_mask = held_mask = nav_mask = 0;
    hold_hint = NULL;
    if (!enabled)
        return;
    sync_pads();

    for (k = 0; k < MAX_PADS; k++)
    {
        pad_t *p = &pads[k];
        unsigned char was[MAX_CONTROLS];
        int mod, mod_down;

        if (!p->used)
            continue;
        memcpy(was, p->down, sizeof(was));
        for (s = 0; s < MAX_CONTROLS; s++)
        {
            p->down[s] = (unsigned char)read_slot(p, s);
            if (p->down[s] && !was[s])
                last_pad = k;
        }
        if (p->pulse > 0)
            p->pulse--;
        mod = p->mod_slot = modifier_slot(p);
        mod_down = mod >= 0 && p->down[mod];
        if (mod >= 0 && p->down[mod] && !was[mod])
            p->mod_used = 0;

        for (s = 0; s < MAX_CONTROLS; s++)
        {
            control_t c;
            if (!p->down[s])
            {
                p->fn_of[s] = 0;
                if (!(s == mod && was[s]))
                    p->consumed[s] = 0;
                continue;
            }
            if (!was[s] && s != mod && !capturing)
            {
                c = slot_control(p->is_gc, s);
                if (mod_down)
                {
                    p->mod_used = 1;
                    p->consumed[s] = 1;
                }
                for (f = 0; f < HK_COUNT; f++)
                {
                    mapping_t m = resolve(p->guid, p->is_gc, f);
                    if (m.combo != (mod_down != 0) || !same_control(m.c, c))
                        continue;
                    p->consumed[s] = 1;
                    p->fn_of[s] = f + 1;
                    p->since[s] = now;
                    p->fired[s] = 0;
                    break;
                }
                if (menu_open && !mod_down && !p->fn_of[s])
                    nav_mask |= nav_of(p, s);
            }
            if (menu_open && !p->consumed[s] && s != mod && !mod_down)
                nav_now |= nav_of(p, s) & (HK_NAV_UP | HK_NAV_DOWN);
            f = p->fn_of[s] - 1;
            if (f < 0 || capturing)
                continue;
            if (functions[f].held)
            {
                held_mask |= 1u << f;
                if (!p->fired[s])
                    pressed_mask |= 1u << f;
                p->fired[s] = 1;
            }
            else if (!p->fired[s])
            {
                if (now - p->since[s] >= (Uint32)functions[f].hold_ms)
                {
                    pressed_mask |= 1u << f;
                    p->fired[s] = 1;
                }
                else
                    hold_hint = f == HK_QUIT ? "Keep holding to quit" : "Keep holding to load the state";
            }
        }

        /* the modifier alone: give the game a short press when it is let go */
        if (mod >= 0 && was[mod] && !p->down[mod])
        {
            if (!p->mod_used && !p->consumed[mod] && !capturing && !menu_open)
                p->pulse = PULSE_FRAMES;
            p->consumed[mod] = 0;
        }
    }

    /* a held direction repeats in the menu */
    if (nav_now && nav_now == nav_held)
    {
        if (now >= nav_repeat_at)
        {
            nav_mask |= nav_now;
            nav_repeat_at = now + 120;
        }
    }
    else
        nav_repeat_at = now + 450;
    nav_held = nav_now;

    if (capturing)
    {
        nav_mask = 0;
        capture_update(now);
    }
}

int hk_active(void) { return enabled; }
const char *hk_name(int f) { return f >= 0 && f < HK_COUNT ? functions[f].key : "?"; }
unsigned hk_pressed(void) { return pressed_mask; }
int hk_held(int function) { return (held_mask >> function) & 1u; }
unsigned hk_nav(void) { return nav_mask; }
const char *hk_hold_hint(void) { return hold_hint; }

int hk_filter(SDL_JoystickID id, int type, int index, int dir, int raw, int for_game)
{
    int k, slot;

    if (!enabled)
        return raw;
    for (k = 0; k < MAX_PADS; k++)
        if (pads[k].used && pads[k].id == id)
            break;
    if (k == MAX_PADS)
        return raw;
    /* raw bindings on a game controller have their own numbering */
    if (pads[k].is_gc != (type == HK_GC_BUTTON || type == HK_GC_AXIS))
        return raw;
    slot = control_slot(type, index, dir);
    if (slot < 0)
        return raw;
    if (slot == pads[k].mod_slot)
    {
        if (for_game)
            return pads[k].pulse > 0;
        /* a fast_forward= on the modifier keeps working until it is combined */
        return raw && !pads[k].mod_used;
    }
    if (pads[k].consumed[slot])
        return 0;
    /* pressed after the last update while the modifier is held */
    if (raw && pads[k].mod_slot >= 0 && pads[k].down[pads[k].mod_slot] && !pads[k].down[slot])
        return 0;
    return raw;
}

/* ------------------------------------------------------- the F1 page */

enum { ROW_MODIFIER = HK_COUNT, ROW_SCOPE, ROW_RESET, ROW_BACK, ROW_COUNT };

static int row;
static int scope_one;           /* changes are saved for this pad type only */
static char status[160];
static char key_ff[24] = "Tab", key_rewind[24] = "Bksp";

static Uint32 capture_start;
static int capture_armed;       /* everything was released */
static int capture_pad = -1;
static int capture_first = -1;  /* slot */
static int capture_combo;
static Uint32 capture_first_at;

void hk_page_set_key_names(const char *ff, const char *rewind)
{
    snprintf(key_ff, sizeof(key_ff), "%.8s", ff && ff[0] ? ff : "-");
    snprintf(key_rewind, sizeof(key_rewind), "%.8s",
             !rewind || !rewind[0] ? "-" : !strcmp(rewind, "Backspace") ? "Bksp" : rewind);
}

static pad_t *page_pad(void)
{
    int k;
    if (last_pad >= 0 && pads[last_pad].used)
        return &pads[last_pad];
    for (k = 0; k < MAX_PADS; k++)
        if (pads[k].used)
            return &pads[k];
    return NULL;
}

/* raw button numbers mean nothing on another kind of pad */
static int scope_is_one(const pad_t *p)
{
    return p && (scope_one || !p->is_gc);
}

static const char *scope_guid(const pad_t *p)
{
    return scope_is_one(p) ? p->guid : "";
}

void hk_page_open(void)
{
    row = 0;
    scope_one = 0;
    capturing = 0;
    status[0] = 0;
}

int hk_page_capturing(void)
{
    return capturing;
}

static void write_setting(const char *guid, int function, mapping_t m)
{
    char key[96], value[64];

    setting_put(guid, function, m);
    snprintf(key, sizeof(key), "pad_%s%s%s", guid, guid[0] ? "_" : "",
             function < 0 ? "modifier" : functions[function].key);
    format_mapping(&m, value, sizeof(value));
    if (!config_file[0] || !sc_config_set(config_file, key, value))
        snprintf(status, sizeof(status), "Could not save; kept until you quit");
}

static void mapping_label(const pad_t *p, const mapping_t *m, char *out, size_t size)
{
    char c[24], mod[24];
    mapping_t mm = resolve(p ? p->guid : "", p ? p->is_gc : 1, -1);

    if (m->c.type == HK_NONE)
    {
        snprintf(out, size, "-");
        return;
    }
    control_label(m->c, c, sizeof(c));
    if (!m->combo)
        snprintf(out, size, "%s", c);
    else if (mm.c.type == HK_NONE)
        snprintf(out, size, "(no modifier)");
    else
    {
        control_label(mm.c, mod, sizeof(mod));
        snprintf(out, size, "%s + %s", mod, c);
    }
}

/* Stores what was pressed for the selected row. */
static void assign(pad_t *p, int function, control_t c, int combo)
{
    const char *guid = scope_guid(p);
    mapping_t m, mod = resolve(p->guid, p->is_gc, -1);
    char label[48], who[64] = "";
    int f;

    memset(&m, 0, sizeof(m));
    m.c = c;
    m.combo = combo;
    control_label(c, label, sizeof(label));

    if (function >= 0 && !combo && same_control(c, mod.c))
    {
        snprintf(status, sizeof(status), "%s is the modifier: hold it and press another", label);
        return;
    }
    /* one combination does one thing: take it away from the previous owner */
    for (f = 0; f < HK_COUNT; f++)
    {
        mapping_t o = resolve(p->guid, p->is_gc, f);
        mapping_t none;
        const setting_t *own = NULL;
        if (f == function)
            continue;
        /* all-pads change: a per-pad override of f that still holds c wins over
         * the all-pads entry, so clear that override as well */
        if (!guid[0] && p->guid[0])
        {
            own = setting_get(p->guid, f);
            if (own && (!same_control(own->m.c, c) || (function >= 0 && own->m.combo != combo)))
                own = NULL;
        }
        if (!own && (!same_control(o.c, c) || (function >= 0 && o.combo != combo)))
            continue;
        memset(&none, 0, sizeof(none));
        write_setting(own ? p->guid : guid, f, none);
        snprintf(who, sizeof(who), "%s", functions[f].label);
    }
    write_setting(guid, function, m);
    if (who[0])
        snprintf(status, sizeof(status), "%s was taken from %s", label, who);
    else if (!combo && ob_input_control_used_by_game((int)(p->id), c.type, c.index, c.dir))
        snprintf(status, sizeof(status), "The game uses %s: it will not get it now", label);
    else
        snprintf(status, sizeof(status), "Saved for %s", scope_is_one(p) ? "this pad type" : "all pads");
    fprintf(stderr, "[RomsetBOR] gamepad shortcuts: %s\n", status);
    /* a setting for this pad type would hide one made for all pads */
    if (!guid[0] && setting_get(p->guid, function))
        write_setting(p->guid, function, m);
}

static void capture_cancel(const char *why)
{
    capturing = 0;
    fprintf(stderr, "[RomsetBOR] gamepad shortcuts: %s\n", why);
    snprintf(status, sizeof(status), "%s", why);
    hk_latch();
}

static void capture_finish(control_t c, int combo)
{
    pad_t *p = &pads[capture_pad];
    capturing = 0;
    status[0] = 0;
    assign(p, row == ROW_MODIFIER ? -1 : row, c, combo);
    hk_latch();
}

static void capture_update(Uint32 now)
{
    int k, s, any = 0;
    control_t c;

    if (now - capture_start >= CAPTURE_MS)
    {
        capture_cancel("No button pressed: unchanged");
        return;
    }
    for (k = 0; k < MAX_PADS; k++)
        for (s = 0; pads[k].used && s < MAX_CONTROLS; s++)
            any |= pads[k].down[s];
    if (!capture_armed)
    {
        capture_armed = !any;
        return;
    }
    if (capture_first < 0)
    {
        for (k = 0; k < MAX_PADS && capture_first < 0; k++)
            for (s = 0; pads[k].used && s < MAX_CONTROLS; s++)
                if (pads[k].down[s])
                {
                    capture_pad = k;
                    capture_first = s;
                    capture_first_at = now;
                    if (row != ROW_MODIFIER && s == pads[k].mod_slot)
                        capture_combo = 1;
                    break;
                }
        /* the modifier mapping may be unused yet */
        if (capture_first >= 0 && row != ROW_MODIFIER && !capture_combo)
        {
            mapping_t mod = resolve(pads[capture_pad].guid, pads[capture_pad].is_gc, -1);
            if (same_control(mod.c, slot_control(pads[capture_pad].is_gc, capture_first)))
                capture_combo = 1;
        }
        return;
    }
    if (!pads[capture_pad].used)
    {
        capture_cancel("Pad unplugged: unchanged");
        return;
    }
    if (capture_combo)
    {
        pad_t *p = &pads[capture_pad];
        for (s = 0; s < MAX_CONTROLS; s++)
            if (s != capture_first && p->down[s])
            {
                capture_finish(slot_control(p->is_gc, s), 1);
                return;
            }
        if (!p->down[capture_first])
            capture_cancel("Hold it and press a second button");
        return;
    }
    c = slot_control(pads[capture_pad].is_gc, capture_first);
    if (pads[capture_pad].down[capture_first])
    {
        /* holding the "back" button cancels */
        if (nav_of(&pads[capture_pad], capture_first) == HK_NAV_BACK &&
            now - capture_first_at >= CANCEL_HOLD_MS)
            capture_cancel("Cancelled");
        return;
    }
    capture_finish(c, 0);
}

static void capture_begin(void)
{
    if (!page_pad())
    {
        snprintf(status, sizeof(status), "Connect a gamepad first");
        return;
    }
    capturing = 1;
    capture_armed = 0;
    capture_first = -1;
    capture_combo = 0;
    capture_start = SDL_GetTicks();
    status[0] = 0;
}

static void reset_all(void)
{
    setting_count = 0;
    snprintf(status, sizeof(status), "%s",
             config_file[0] && sc_config_remove_prefix(config_file, "pad_")
                 ? "All shortcuts are back to the defaults"
                 : "Could not change the settings file");
}

static void activate(void)
{
    if (row == ROW_SCOPE)
        scope_one = !scope_one;
    else if (row == ROW_RESET)
        reset_all();
    else if (row != ROW_BACK)
        capture_begin();
}

static void clear_row(void)
{
    pad_t *p = page_pad();
    mapping_t none;
    int f = row == ROW_MODIFIER ? -1 : row;

    if (row > ROW_MODIFIER)
        return;
    memset(&none, 0, sizeof(none));
    write_setting(scope_guid(p), f, none);
    if (p && !scope_is_one(p) && setting_get(p->guid, f))
        write_setting(p->guid, f, none);
    snprintf(status, sizeof(status), "Cleared");
}

int hk_page_nav(unsigned nav)
{
    if (capturing)
        return 1;
    if (nav & (HK_NAV_UP | HK_NAV_DOWN))
    {
        row = (row + ((nav & HK_NAV_UP) ? ROW_COUNT - 1 : 1)) % ROW_COUNT;
        status[0] = 0;
    }
    if ((nav & (HK_NAV_LEFT | HK_NAV_RIGHT)) && row == ROW_SCOPE)
        scope_one = !scope_one;
    if (nav & HK_NAV_CLEAR)
        clear_row();
    if (nav & HK_NAV_OK)
    {
        if (row == ROW_BACK)
            return 0;
        activate();
    }
    return !(nav & HK_NAV_BACK);
}

int hk_page_key(SDL_Keycode sym)
{
    if (capturing)
    {
        if (sym == SDLK_ESCAPE)
            capture_cancel("Cancelled");
        return 1;
    }
    switch (sym)
    {
    case SDLK_UP:    return hk_page_nav(HK_NAV_UP);
    case SDLK_DOWN:  return hk_page_nav(HK_NAV_DOWN);
    case SDLK_LEFT:  return hk_page_nav(HK_NAV_LEFT);
    case SDLK_RIGHT: return hk_page_nav(HK_NAV_RIGHT);
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE: return hk_page_nav(HK_NAV_OK);
    case SDLK_DELETE:
    case SDLK_BACKSPACE: return hk_page_nav(HK_NAV_CLEAR);
    case SDLK_ESCAPE: return 0;
    default: return 1;
    }
}

static void fit(char *s, size_t cols)
{
    if (cols > 1 && strlen(s) > cols)
        s[cols] = 0;
}

void hk_page_draw(ob_overlay *overlay, int x, int y, int width, int height, int s)
{
    pad_t *p = page_pad();
    const menu_theme_t *t = menu_theme_current();
    int lh = 9 * s;
    int cw = 6 * s;
    int cols = (width - 4 * s) / cw;
    int footer_h = 4 * lh + 2 * s;
    int foot_y = y + height - footer_h;
    int rows_top = y + 2 * lh + s;
    int visible = (foot_y - rows_top) / lh;
    int first, i, yy;
    char line[200], label[64], extra[160] = "";

    if (p)
    {
        char name[128];
        size_t n;
        for (n = 0; p->name[n] && n + 1 < sizeof(name); n++)
            name[n] = (p->name[n] >= 32 && p->name[n] < 127) ? p->name[n] : '?';
        name[n] = 0;
        snprintf(line, sizeof(line), "Pad: %s", name);
    }
    else
        snprintf(line, sizeof(line), "No gamepad connected");
    fit(line, (size_t)cols);
    ob_overlay_text(overlay, x + 2 * s, y, line, t->info, s);

    if (visible < 3)
        visible = 3;
    if (visible > ROW_COUNT)
        visible = ROW_COUNT;
    first = row - visible / 2;
    if (first > ROW_COUNT - visible)
        first = ROW_COUNT - visible;
    if (first < 0)
        first = 0;
    yy = rows_top;
    for (i = first; i < first + visible; i++, yy += lh)
    {
        const char *mark = i == row ? ">" : " ";
        if (i < HK_COUNT)
        {
            mapping_t m = resolve(p ? p->guid : "", p ? p->is_gc : 1, i);
            const char *kbd = i == HK_FAST_FORWARD ? key_ff : i == HK_REWIND ? key_rewind : functions[i].kbd;
            mapping_label(p, &m, label, sizeof(label));
            snprintf(line, sizeof(line), "%s %-14s %-5s %s", mark, functions[i].label, kbd, label);
        }
        else if (i == ROW_MODIFIER)
        {
            mapping_t m = resolve(p ? p->guid : "", p ? p->is_gc : 1, -1);
            mapping_label(p, &m, label, sizeof(label));
            snprintf(line, sizeof(line), "%s %-20s %s", mark, "Modifier button", label);
        }
        else if (i == ROW_SCOPE)
            snprintf(line, sizeof(line), "%s %-20s %s", mark, "Save changes for",
                     scope_is_one(p) ? "this pad type" : "all pads");
        else
            snprintf(line, sizeof(line), "%s %s", mark,
                     i == ROW_RESET ? "Reset all to defaults" : "Back");
        fit(line, (size_t)cols);
        ob_overlay_text(overlay, x + 2 * s, yy, line, i == row ? t->accent : t->text, s);
    }

    yy = foot_y;
    if (capturing)
    {
        int left = (CAPTURE_MS - (int)(SDL_GetTicks() - capture_start) + 999) / 1000;
        snprintf(line, sizeof(line), "%s (%d)",
                 capture_combo ? "Now press the second button" :
                 row == ROW_MODIFIER ? "Press the new modifier button" :
                 "Press a button or combination", left > 0 ? left : 0);
        fit(line, (size_t)cols);
        ob_overlay_text(overlay, x + 2 * s, yy, line, t->warning, s);
        ob_overlay_text(overlay, x + 2 * s, yy + lh,
                        p && !p->is_gc ? "Cancel: wait, hold button 1, or Esc"
                                       : "Cancel: wait, hold B, or Esc",
                        t->success, s);
        return;
    }
    snprintf(line, sizeof(line), "%s", status);
    fit(line, (size_t)cols);
    ob_overlay_text(overlay, x + 2 * s, yy, line, t->warning, s);
    if (p && p->is_gc)
    {
        static const struct { int first, last; const char *name; } more[] = {
            { SDL_CONTROLLER_BUTTON_GUIDE, SDL_CONTROLLER_BUTTON_GUIDE, "Guide" },
            { SDL_CONTROLLER_BUTTON_MISC1, SDL_CONTROLLER_BUTTON_MISC1, "Misc" },
            { SDL_CONTROLLER_BUTTON_PADDLE1, SDL_CONTROLLER_BUTTON_PADDLE4, "Paddles" },
            { SDL_CONTROLLER_BUTTON_TOUCHPAD, SDL_CONTROLLER_BUTTON_TOUCHPAD, "Touchpad" },
        };
        int i2, b;
        for (i2 = 0; i2 < (int)(sizeof(more) / sizeof(more[0])); i2++)
            for (b = more[i2].first; b <= more[i2].last; b++)
                if (SDL_GameControllerHasButton(p->gc, (SDL_GameControllerButton)b))
                {
                    snprintf(extra + strlen(extra), sizeof(extra) - strlen(extra), "%s%s",
                             extra[0] ? ", " : "Also: ", more[i2].name);
                    break;
                }
        fit(extra, (size_t)cols);
        ob_overlay_text(overlay, x + 2 * s, yy + lh, extra, t->info, s);
    }
    snprintf(line, sizeof(line), "%s", p && !p->is_gc ? "Button 0/Enter: change  2/Del: clear"
                                                      : "A/Enter: change  X/Del: clear");
    fit(line, (size_t)cols);
    ob_overlay_text(overlay, x + 2 * s, yy + 2 * lh, line, t->success, s);
    snprintf(line, sizeof(line), "%s", p && !p->is_gc ? "Button 1/Esc: back" : "B/Esc: back");
    ob_overlay_text(overlay, x + 2 * s, yy + 3 * lh, line, t->success, s);
}
