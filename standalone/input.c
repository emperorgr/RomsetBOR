/*
 * Standalone host input: SDL GameController database, GameController and raw
 * joystick fallback, romsetbor_controls.ini, hot-plug and diagnostics.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <SDL.h>

#include "libretro.h"
#include "controls_ini.h"
#include "overlay.h"
#include "input.h"
#include "hotkeys.h"

#define MAX_DEVICES 32
#define MAX_PLAYERS 4
#define LOG_ENTRIES 12
#define DEFAULT_DEADZONE 12000
#define STICK_THRESHOLD 11000
#define TRIGGER_THRESHOLD 8000

typedef struct
{
    int present;
    int is_gc;
    int duplicate_of;
    int player;
    SDL_JoystickID instance;
    SDL_GameController *gc;
    SDL_Joystick *joy;
    char guid[40];
    char name[256];
    char norm_name[128];
    Uint16 vendor;
    Uint16 product;
    int buttons;
    int axes;
    int hats;
} device_t;

static device_t devices[MAX_DEVICES];
static int device_count;
static int need_enum;

static ob_controls cfg;
static char controls_path[1024];
static int analog_default = 1;

static int player_device[MAX_PLAYERS];
static uint16_t retro_buttons[MAX_PLAYERS];
static int16_t analog_value[MAX_PLAYERS][2]; /* x, y */
static uint32_t raw_actions[MAX_PLAYERS];
static uint32_t prev_actions[MAX_PLAYERS];
static int fast_forward_pressed;
static int macro_frame[MAX_PLAYERS][OB_CTRL_MAX_MACROS];
static int macro_prev[MAX_PLAYERS][OB_CTRL_MAX_MACROS];

static unsigned char input_log[MAX_PLAYERS][LOG_ENTRIES];
static int input_log_count[MAX_PLAYERS];

/* ------------------------------------------------------------------ utils */

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

static void str_lower(char *s)
{
    for (; *s; s++)
        *s = (char)tolower((unsigned char)*s);
}

static void normalise_name(const char *in, char *out, size_t size)
{
    size_t n = 0;
    if (!out || !size)
        return;
    for (; in && *in && n + 1 < size; in++)
    {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c))
            out[n++] = (char)tolower(c);
    }
    out[n] = 0;
}

static int same_identity(const device_t *a, const device_t *b)
{
    /* Only collapse cross-type duplicates (XInput and DirectInput exposing
     * the same physical pad). Two identical pads of the same type with the
     * same GUID are kept as separate devices. */
    if (a->is_gc == b->is_gc)
        return 0;
    if (a->guid[0] && b->guid[0] && !strcmp(a->guid, b->guid))
        return 1;
    if (a->vendor && a->product && a->vendor == b->vendor &&
        a->product == b->product && a->norm_name[0] &&
        !strcmp(a->norm_name, b->norm_name))
        return 1;
    return 0;
}

/* --------------------------------------------------------------- database */

/* Embedded copy of standalone/gamecontrollerdb.txt (gc_db.c). */
extern const unsigned char ob_gc_db[];
extern const unsigned char ob_gc_db_end[];

static void add_mapping_file(const char *path, const char *what)
{
    int added;
    if (!path || !path[0] || !file_exists(path))
        return;
    added = SDL_GameControllerAddMappingsFromFile(path);
    if (added < 0)
        fprintf(stderr, "input: %s controller database '%s': %s\n",
                what, path, SDL_GetError());
    else
        fprintf(stderr, "input: %s controller database '%s' (%d mappings)\n",
                what, path, added);
}

static void load_controller_db(const char *save_dir)
{
    char base_path[1024], path[1200];
    char *base;
    int found = 0;

    base = SDL_GetBasePath();
    base_path[0] = 0;
    if (base)
    {
        snprintf(base_path, sizeof(base_path), "%s", base);
        SDL_free(base);
    }

    /* bundled file, next to the executable */
    if (base_path[0])
    {
        snprintf(path, sizeof(path), "%sgamecontrollerdb.txt", base_path);
        if (file_exists(path))
        {
            add_mapping_file(path, "bundled");
            found = 1;
        }
    }
    /* bundled file in the save/data directory (only when it is a different
     * file from the one next to the executable) */
    if (!found && save_dir && save_dir[0])
    {
        snprintf(path, sizeof(path), "%s%cgamecontrollerdb.txt", save_dir,
                 strchr(save_dir, '\\') ? '\\' : '/');
        if (file_exists(path))
        {
            add_mapping_file(path, "bundled");
            found = 1;
        }
    }
    /* optional user additions (loaded last, so they can override) */
    if (save_dir && save_dir[0])
    {
        snprintf(path, sizeof(path), "%s%cgamecontrollerdb_user.txt", save_dir,
                 strchr(save_dir, '\\') ? '\\' : '/');
        add_mapping_file(path, "user");
        snprintf(path, sizeof(path), "%s%cuser_gamecontrollerdb.txt", save_dir,
                 strchr(save_dir, '\\') ? '\\' : '/');
        add_mapping_file(path, "user");
    }

    if (!found)
    {
        size_t len = (size_t)(ob_gc_db_end - ob_gc_db);
        SDL_RWops *rw = SDL_RWFromConstMem(ob_gc_db, (int)len);
        if (rw)
        {
            int added = SDL_GameControllerAddMappingsFromRW(rw, 1);
            if (added < 0)
                fprintf(stderr, "input: embedded controller database: %s\n", SDL_GetError());
            else
                fprintf(stderr, "input: embedded controller database (%d mappings)\n", added);
        }
    }
}

/* ----------------------------------------------------------------- devices */

static void close_devices(void)
{
    int i;
    for (i = 0; i < device_count; i++)
    {
        if (devices[i].gc)
            SDL_GameControllerClose(devices[i].gc);
        else if (devices[i].joy)
            SDL_JoystickClose(devices[i].joy);
        devices[i].gc = NULL;
        devices[i].joy = NULL;
    }
    device_count = 0;
}

static void resolve_keys(void)
{
    int p, a, m, b;
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        ob_player_controls *pc = &cfg.player[p];
        for (a = 0; a < OB_ACTION_COUNT; a++)
            for (b = 0; b < pc->action[a].count; b++)
            {
                ob_binding *bd = &pc->action[a].bind[b];
                if (bd->type == OB_BIND_KEY)
                {
                    SDL_Keycode kc = SDL_GetKeyFromName(bd->text);
                    if (kc == SDLK_UNKNOWN && strlen(bd->text) == 1)
                    {
                        char low[2] = { (char)tolower((unsigned char)bd->text[0]), 0 };
                        kc = SDL_GetKeyFromName(low);
                    }
                    bd->index = (int)kc;
                }
            }
        for (b = 0; b < pc->fast_forward.count; b++)
        {
            ob_binding *bd = &pc->fast_forward.bind[b];
            if (bd->type == OB_BIND_KEY)
            {
                SDL_Keycode kc = SDL_GetKeyFromName(bd->text);
                if (kc == SDLK_UNKNOWN && strlen(bd->text) == 1)
                {
                    char low[2] = { (char)tolower((unsigned char)bd->text[0]), 0 };
                    kc = SDL_GetKeyFromName(low);
                }
                bd->index = (int)kc;
            }
        }
        for (m = 0; m < OB_CTRL_MAX_MACROS; m++)
            for (b = 0; b < pc->macro[m].trigger.count; b++)
            {
                ob_binding *bd = &pc->macro[m].trigger.bind[b];
                if (bd->type == OB_BIND_KEY)
                {
                    SDL_Keycode kc = SDL_GetKeyFromName(bd->text);
                    if (kc == SDLK_UNKNOWN && strlen(bd->text) == 1)
                    {
                        char low[2] = { (char)tolower((unsigned char)bd->text[0]), 0 };
                        kc = SDL_GetKeyFromName(low);
                    }
                    bd->index = (int)kc;
                }
            }
    }
}

static int eligible(int idx, int player)
{
    if (idx < 0 || idx >= device_count)
        return 0;
    if (!devices[idx].present || devices[idx].duplicate_of >= 0)
        return 0;
    if (devices[idx].player >= 0)
        return 0;
    if (!devices[idx].is_gc && !cfg.player[player].has_mapping)
        return 0;
    return 1;
}

static void assign_players(void)
{
    int p, i;
    int claimed[MAX_DEVICES];

    for (i = 0; i < device_count; i++)
    {
        devices[i].player = -1;
        claimed[i] = 0;
    }
    for (p = 0; p < MAX_PLAYERS; p++)
        player_device[p] = -1;

    /* 1. explicit GUID locks */
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        if (!cfg.player[p].has_guid)
            continue;
        for (i = 0; i < device_count; i++)
        {
            if (claimed[i] || !devices[i].present || devices[i].duplicate_of >= 0)
                continue;
            if (strcmp(devices[i].guid, cfg.player[p].guid))
                continue;
            devices[i].player = p;
            player_device[p] = i;
            claimed[i] = 1;
            break;
        }
    }

    /* 2. connection order fallback */
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        if (player_device[p] >= 0)
            continue;
        for (i = 0; i < device_count; i++)
        {
            if (!eligible(i, p))
                continue;
            devices[i].player = p;
            player_device[p] = i;
            claimed[i] = 1;
            break;
        }
    }
}

static void enumerate_devices(void)
{
    int i, n;

    close_devices();
    need_enum = 0;

    n = SDL_NumJoysticks();
    if (n > MAX_DEVICES)
        n = MAX_DEVICES;
    for (i = 0; i < n; i++)
    {
        device_t *d = &devices[device_count];
        SDL_Joystick *joy = NULL;

        memset(d, 0, sizeof(*d));
        d->present = 1;
        d->player = -1;
        d->duplicate_of = -1;
        d->is_gc = SDL_IsGameController(i);
        if (d->is_gc)
        {
            d->gc = SDL_GameControllerOpen(i);
            if (!d->gc)
                continue;
            d->joy = SDL_GameControllerGetJoystick(d->gc);
        }
        else
        {
            d->joy = SDL_JoystickOpen(i);
            if (!d->joy)
                continue;
        }
        joy = d->joy;
        {
            SDL_JoystickGUID g = SDL_JoystickGetGUID(joy);
            SDL_JoystickGetGUIDString(g, d->guid, sizeof(d->guid));
        }
        {
            const char *name = SDL_JoystickName(joy);
            snprintf(d->name, sizeof(d->name), "%s", name ? name : "?");
        }
        normalise_name(d->name, d->norm_name, sizeof(d->norm_name));
        d->instance = SDL_JoystickInstanceID(joy);
        d->vendor = SDL_JoystickGetVendor(joy);
        d->product = SDL_JoystickGetProduct(joy);
        d->buttons = SDL_JoystickNumButtons(joy);
        d->axes = SDL_JoystickNumAxes(joy);
        d->hats = SDL_JoystickNumHats(joy);
        device_count++;
    }

    /* XInput/DirectInput duplication: keep the GameController. */
    for (i = 0; i < device_count; i++)
    {
        int j;
        for (j = 0; j < i; j++)
        {
            if (devices[j].duplicate_of >= 0)
                continue;
            if (!same_identity(&devices[i], &devices[j]))
                continue;
            if (devices[i].is_gc && !devices[j].is_gc)
            {
                devices[j].duplicate_of = i;
                devices[i].duplicate_of = -1;
            }
            else
                devices[i].duplicate_of = j;
            break;
        }
    }

    assign_players();
}

/* ---------------------------------------------------------------- bindings */

static int key_down(SDL_Keycode kc)
{
    SDL_Scancode sc;
    const Uint8 *keys;
    if ((int)kc == 0)
        return 0;
    sc = SDL_GetScancodeFromKey(kc);
    if (sc == SDL_SCANCODE_UNKNOWN)
        return 0;
    keys = SDL_GetKeyboardState(NULL);
    return keys[sc] != 0;
}

/* Who is asking: the game, the host's fast_forward= binding, or the Exit game
 * combination (which keeps reading the pad as it is). */
enum { FOR_GAME, FOR_HOST, FOR_EXIT };

static int filtered(const device_t *d, int type, int index, int dir, int raw, int who)
{
    if (who == FOR_EXIT)
        return raw;
    return hk_filter(d->instance, type, index, dir, raw, who == FOR_GAME);
}

static int gc_button(const device_t *d, SDL_GameControllerButton b)
{
    return filtered(d, HK_GC_BUTTON, (int)b, 1, SDL_GameControllerGetButton(d->gc, b), FOR_GAME);
}

static int gc_trigger(const device_t *d, SDL_GameControllerAxis a)
{
    return filtered(d, HK_GC_AXIS, (int)a, 1,
                    SDL_GameControllerGetAxis(d->gc, a) > TRIGGER_THRESHOLD, FOR_GAME);
}

static int binding_raw(const ob_binding *b, int dev_idx, int deadzone);

static int binding_active(const ob_binding *b, int dev_idx, int deadzone, int who)
{
    static const int kind[] = { 0, HK_GC_BUTTON, HK_GC_AXIS, HK_JS_BUTTON, HK_JS_AXIS, HK_JS_HAT };
    int v = binding_raw(b, dev_idx, deadzone);

    if (b->type == OB_BIND_KEY || dev_idx < 0 || dev_idx >= device_count ||
        b->type <= OB_BIND_NONE || b->type >= OB_BIND_KEY)
        return v;
    return filtered(&devices[dev_idx], kind[b->type], b->index, b->dir, v, who);
}

static int binding_raw(const ob_binding *b, int dev_idx, int deadzone)
{
    device_t *d = (dev_idx >= 0 && dev_idx < device_count) ? &devices[dev_idx] : NULL;

    switch (b->type)
    {
    case OB_BIND_KEY:
        return key_down((SDL_Keycode)b->index);
    case OB_BIND_GC_BUTTON:
        return d && d->is_gc && d->gc &&
               SDL_GameControllerGetButton(d->gc, (SDL_GameControllerButton)b->index);
    case OB_BIND_GC_AXIS:
        if (d && d->is_gc && d->gc)
        {
            int v = SDL_GameControllerGetAxis(d->gc, (SDL_GameControllerAxis)b->index);
            int t = (b->index >= 4) ? TRIGGER_THRESHOLD
                                    : (deadzone > 0 ? deadzone : STICK_THRESHOLD);
            return b->dir > 0 ? v > t : v < -t;
        }
        return 0;
    case OB_BIND_JS_BUTTON:
        return d && d->joy && b->index < SDL_JoystickNumButtons(d->joy) &&
               SDL_JoystickGetButton(d->joy, b->index);
    case OB_BIND_JS_AXIS:
        if (d && d->joy && b->index < SDL_JoystickNumAxes(d->joy))
        {
            int v = SDL_JoystickGetAxis(d->joy, b->index);
            if (deadzone <= 0)
                deadzone = DEFAULT_DEADZONE;
            return b->dir > 0 ? v > deadzone : v < -deadzone;
        }
        return 0;
    case OB_BIND_JS_HAT:
        return d && d->joy && b->index < SDL_JoystickNumHats(d->joy) &&
               (SDL_JoystickGetHat(d->joy, b->index) & b->dir) != 0;
    default:
        return 0;
    }
}

static int any_binding(const ob_action_binding *ab, int dev_idx, int deadzone, int who)
{
    int i;
    for (i = 0; i < ab->count; i++)
        if (binding_active(&ab->bind[i], dev_idx, deadzone, who))
            return 1;
    return 0;
}

static int all_bindings(const ob_action_binding *ab, int dev_idx, int deadzone)
{
    int i;
    if (!ab->count)
        return 0;
    for (i = 0; i < ab->count; i++)
        if (!binding_active(&ab->bind[i], dev_idx, deadzone, FOR_EXIT))
            return 0;
    return 1;
}

/* Keyboard used to drive player 1 in the old host. Kept so the engine's own
 * menus and the documented keys keep working even with a controls file. */
static uint32_t legacy_keyboard_actions(void)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    uint32_t a = 0;

    if (k[SDL_SCANCODE_UP])    a |= OB_ACTION_BIT(OB_ACTION_UP);
    if (k[SDL_SCANCODE_DOWN])  a |= OB_ACTION_BIT(OB_ACTION_DOWN);
    if (k[SDL_SCANCODE_LEFT])  a |= OB_ACTION_BIT(OB_ACTION_LEFT);
    if (k[SDL_SCANCODE_RIGHT]) a |= OB_ACTION_BIT(OB_ACTION_RIGHT);
    if (k[SDL_SCANCODE_Z])     a |= OB_ACTION_BIT(OB_ACTION_JUMP);
    if (k[SDL_SCANCODE_X])     a |= OB_ACTION_BIT(OB_ACTION_SPECIAL);
    if (k[SDL_SCANCODE_A])     a |= OB_ACTION_BIT(OB_ACTION_ATTACK);
    if (k[SDL_SCANCODE_S])     a |= OB_ACTION_BIT(OB_ACTION_ATTACK2);
    if (k[SDL_SCANCODE_Q])     a |= OB_ACTION_BIT(OB_ACTION_ATTACK3);
    if (k[SDL_SCANCODE_W])     a |= OB_ACTION_BIT(OB_ACTION_ATTACK4);
    if (k[SDL_SCANCODE_RETURN]) a |= OB_ACTION_BIT(OB_ACTION_START);
    return a;
}

/* RetroArch-style layout used when a player has no mapping in the file. */
static uint32_t legacy_pad_actions(int dev_idx)
{
    device_t *d = (dev_idx >= 0 && dev_idx < device_count) ? &devices[dev_idx] : NULL;
    uint32_t a = 0;

    if (!d || !d->is_gc || !d->gc)
        return 0;
    if (gc_button(d, SDL_CONTROLLER_BUTTON_DPAD_UP))
        a |= OB_ACTION_BIT(OB_ACTION_UP);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_DPAD_DOWN))
        a |= OB_ACTION_BIT(OB_ACTION_DOWN);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_DPAD_LEFT))
        a |= OB_ACTION_BIT(OB_ACTION_LEFT);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
        a |= OB_ACTION_BIT(OB_ACTION_RIGHT);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_X))
        a |= OB_ACTION_BIT(OB_ACTION_ATTACK);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_Y))
        a |= OB_ACTION_BIT(OB_ACTION_ATTACK2);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))
        a |= OB_ACTION_BIT(OB_ACTION_ATTACK3);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
        a |= OB_ACTION_BIT(OB_ACTION_ATTACK4);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_A))
        a |= OB_ACTION_BIT(OB_ACTION_JUMP);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_B))
        a |= OB_ACTION_BIT(OB_ACTION_SPECIAL);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_START))
        a |= OB_ACTION_BIT(OB_ACTION_START);
    if (gc_button(d, SDL_CONTROLLER_BUTTON_RIGHTSTICK))
        a |= OB_ACTION_BIT(OB_ACTION_SCREENSHOT);
    return a;
}

static int exit_held[4];

int ob_input_exit_game(int port)
{
    return (port >= 0 && port < 4) ? exit_held[port] : 0;
}

/* The Select+Start default of Exit game. While gamepad shortcuts are on, the
 * "Quit" shortcut (same buttons unless changed) takes its place. */
static int default_exit_combo(const device_t *d)
{
    return d && d->is_gc && d->gc && !hk_active() &&
           SDL_GameControllerGetButton(d->gc, SDL_CONTROLLER_BUTTON_BACK) &&
           SDL_GameControllerGetButton(d->gc, SDL_CONTROLLER_BUTTON_START);
}

static uint32_t player_actions(int p)
{
    ob_player_controls *pc = &cfg.player[p];
    int dev = player_device[p];
    int dz = pc->deadzone >= 0 ? pc->deadzone : DEFAULT_DEADZONE;
    uint32_t a = 0;
    int i;

    if (pc->has_mapping)
    {
        for (i = 0; i < OB_ACTION_COUNT; i++)
            if (i != OB_ACTION_EXIT && any_binding(&pc->action[i], dev, dz, FOR_GAME))
                a |= OB_ACTION_BIT(i);
        if (pc->action[OB_ACTION_EXIT].count)
            exit_held[p] = all_bindings(&pc->action[OB_ACTION_EXIT], dev, dz);
        else
        {
            /* A file that predates the exit action keeps the Select+Start default. */
            device_t *ld = (dev >= 0 && dev < device_count) ? &devices[dev] : NULL;
            exit_held[p] = default_exit_combo(ld);
        }
    }
    else
    {
        device_t *ld = (dev >= 0 && dev < device_count) ? &devices[dev] : NULL;
        a |= legacy_pad_actions(dev);
        exit_held[p] = default_exit_combo(ld);
    }

    /* Keyboard always drives player 1. A key binding in the player's own
     * section is evaluated above, this is the historical fixed layout. */
    if (p == 0)
        a |= legacy_keyboard_actions();

    /* Macros: off unless a trigger and a sequence are configured. */
    for (i = 0; i < OB_CTRL_MAX_MACROS; i++)
    {
        ob_macro *m = &pc->macro[i];
        int trig;
        if (!m->used || !m->trigger.count || !m->step_count)
            continue;
        trig = any_binding(&m->trigger, dev, dz, FOR_GAME);
        if (trig && !macro_prev[p][i])
            macro_frame[p][i] = 0;
        macro_prev[p][i] = trig;
        if (macro_frame[p][i] >= 0)
        {
            int s;
            for (s = 0; s < m->step_count; s++)
                if (macro_frame[p][i] >= m->step[s].start &&
                    macro_frame[p][i] < m->step[s].start + m->step[s].hold)
                    a |= OB_ACTION_BIT(m->step[s].action);
            macro_frame[p][i]++;
            {
                int max_end = 0;
                for (s = 0; s < m->step_count; s++)
                    if (m->step[s].start + m->step[s].hold > max_end)
                        max_end = m->step[s].start + m->step[s].hold;
                if (macro_frame[p][i] > max_end)
                    macro_frame[p][i] = -1;
            }
        }
    }

    return a;
}

static uint16_t actions_to_retro(uint32_t a)
{
    uint16_t b = 0;
    if (a & OB_ACTION_BIT(OB_ACTION_UP))         b |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
    if (a & OB_ACTION_BIT(OB_ACTION_DOWN))       b |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
    if (a & OB_ACTION_BIT(OB_ACTION_LEFT))       b |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
    if (a & OB_ACTION_BIT(OB_ACTION_RIGHT))      b |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
    if (a & OB_ACTION_BIT(OB_ACTION_ATTACK))     b |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
    if (a & OB_ACTION_BIT(OB_ACTION_ATTACK2))    b |= 1u << RETRO_DEVICE_ID_JOYPAD_X;
    if (a & OB_ACTION_BIT(OB_ACTION_ATTACK3))    b |= 1u << RETRO_DEVICE_ID_JOYPAD_L;
    if (a & OB_ACTION_BIT(OB_ACTION_ATTACK4))    b |= 1u << RETRO_DEVICE_ID_JOYPAD_R;
    if (a & OB_ACTION_BIT(OB_ACTION_JUMP))       b |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
    if (a & OB_ACTION_BIT(OB_ACTION_SPECIAL))    b |= 1u << RETRO_DEVICE_ID_JOYPAD_A;
    if (a & OB_ACTION_BIT(OB_ACTION_START))      b |= 1u << RETRO_DEVICE_ID_JOYPAD_START;
    if (a & OB_ACTION_BIT(OB_ACTION_SCREENSHOT)) b |= 1u << RETRO_DEVICE_ID_JOYPAD_R3;
    return b;
}

static uint16_t extra_retro(int p)
{
    device_t *d = (player_device[p] >= 0) ? &devices[player_device[p]] : NULL;
    uint16_t b = 0;

    if (d && d->is_gc && d->gc)
    {
        if (gc_button(d, SDL_CONTROLLER_BUTTON_BACK))
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
        if (gc_trigger(d, SDL_CONTROLLER_AXIS_TRIGGERLEFT))
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_L2;
        if (gc_trigger(d, SDL_CONTROLLER_AXIS_TRIGGERRIGHT))
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_R2;
        if (gc_button(d, SDL_CONTROLLER_BUTTON_LEFTSTICK))
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_L3;
    }
    if (p == 0)
    {
        const Uint8 *k = SDL_GetKeyboardState(NULL);
        if (k[SDL_SCANCODE_RSHIFT])
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
    }
    return b;
}

static void update_analog(int p)
{
    ob_player_controls *pc = &cfg.player[p];
    device_t *d = (player_device[p] >= 0) ? &devices[player_device[p]] : NULL;
    int enabled = pc->analog_dpad >= 0 ? pc->analog_dpad : analog_default;
    int dz = pc->deadzone >= 0 ? pc->deadzone : DEFAULT_DEADZONE;

    analog_value[p][0] = 0;
    analog_value[p][1] = 0;
    if (!enabled || !d)
        return;
    if (d->is_gc && d->gc)
    {
        analog_value[p][0] = SDL_GameControllerGetAxis(d->gc, SDL_CONTROLLER_AXIS_LEFTX);
        analog_value[p][1] = SDL_GameControllerGetAxis(d->gc, SDL_CONTROLLER_AXIS_LEFTY);
    }
    else if (d->joy && d->axes >= 2)
    {
        analog_value[p][0] = SDL_JoystickGetAxis(d->joy, 0);
        analog_value[p][1] = SDL_JoystickGetAxis(d->joy, 1);
    }
    {
        int a;
        for (a = 0; a < 2; a++)
        {
            int dir = analog_value[p][a] < 0 ? -1 : 1;
            if (analog_value[p][a] &&
                !filtered(d, d->is_gc ? HK_GC_AXIS : HK_JS_AXIS, a, dir, 1, FOR_GAME))
                analog_value[p][a] = 0;
        }
    }
    /* Respect the player's deadzone before the core's D-pad threshold. */
    if (analog_value[p][0] > -dz && analog_value[p][0] < dz)
        analog_value[p][0] = 0;
    if (analog_value[p][1] > -dz && analog_value[p][1] < dz)
        analog_value[p][1] = 0;
}

static void log_action(int p, int action)
{
    if (input_log_count[p] < LOG_ENTRIES)
        input_log[p][input_log_count[p]++] = (unsigned char)action;
    else
    {
        memmove(input_log[p], input_log[p] + 1, LOG_ENTRIES - 1);
        input_log[p][LOG_ENTRIES - 1] = (unsigned char)action;
    }
}

/* -------------------------------------------------------------------- API */

int ob_input_init(const char *save_dir, const char *path, int analog)
{
    ob_controls_init(&cfg);
    analog_default = analog ? 1 : 0;

    if (path && path[0])
        snprintf(controls_path, sizeof(controls_path), "%s", path);
    else
        snprintf(controls_path, sizeof(controls_path), "%s%cromsetbor_controls.ini",
                 save_dir ? save_dir : ".", (save_dir && strchr(save_dir, '\\')) ? '\\' : '/');

    if (!ob_controls_load(&cfg, controls_path))
    {
        if (file_exists(controls_path))
        {
            fprintf(stderr, "input: %s: %s\n", controls_path, cfg.error);
            cfg.loaded = 0;
        }
        else
            fprintf(stderr, "input: no controls file at '%s' (using defaults)\n", controls_path);
    }
    else
        fprintf(stderr, "input: loaded controls file '%s'\n", controls_path);

    resolve_keys();
    load_controller_db(save_dir);
    memset(macro_frame, 0xFF, sizeof(macro_frame));
    memset(macro_prev, 0, sizeof(macro_prev));
    memset(player_device, 0xFF, sizeof(player_device));
    enumerate_devices();
    return 1;
}

void ob_input_shutdown(void)
{
    close_devices();
}

const char *ob_input_controls_path(void)
{
    return controls_path;
}

void ob_input_handle_event(const SDL_Event *event)
{
    if (!event)
        return;
    switch (event->type)
    {
    case SDL_JOYDEVICEADDED:
    case SDL_JOYDEVICEREMOVED:
    case SDL_CONTROLLERDEVICEADDED:
    case SDL_CONTROLLERDEVICEREMOVED:
        need_enum = 1;
        break;
    default:
        break;
    }
}

int ob_input_device_handles(int index, SDL_GameController **gc, SDL_Joystick **joy)
{
    if (index < 0 || index >= device_count || !devices[index].joy)
        return 0;
    *gc = devices[index].gc;
    *joy = devices[index].joy;
    return 1;
}

void ob_input_refresh(void)
{
    if (need_enum)
        enumerate_devices();
}

int ob_input_control_used_by_game(SDL_JoystickID id, int type, int index, int dir)
{
    static const int kind[] = { 0, HK_GC_BUTTON, HK_GC_AXIS, HK_JS_BUTTON, HK_JS_AXIS, HK_JS_HAT };
    int d, p, a, b, gc;

    for (d = 0; d < device_count; d++)
        if (devices[d].instance == id && devices[d].duplicate_of < 0)
            break;
    if (d == device_count)
        return 0;
    gc = devices[d].is_gc;
    p = devices[d].player;

    if (p >= 0 && cfg.player[p].has_mapping)
    {
        for (a = 0; a < OB_ACTION_COUNT; a++)
            for (b = 0; a != OB_ACTION_EXIT && b < cfg.player[p].action[a].count; b++)
            {
                const ob_binding *bd = &cfg.player[p].action[a].bind[b];
                if (bd->type > OB_BIND_NONE && bd->type < OB_BIND_KEY && kind[bd->type] == type &&
                    bd->index == index &&
                    (type == HK_GC_BUTTON || type == HK_JS_BUTTON || bd->dir == dir))
                    return 1;
            }
    }
    if (!gc)
        return (type == HK_JS_AXIS && index < 2 && p >= 0);
    /* what every game controller sends without a controls file */
    if (type == HK_GC_AXIS)
        return index != SDL_CONTROLLER_AXIS_RIGHTX && index != SDL_CONTROLLER_AXIS_RIGHTY;
    if (type != HK_GC_BUTTON)
        return 0;
    if (index == SDL_CONTROLLER_BUTTON_BACK || index == SDL_CONTROLLER_BUTTON_LEFTSTICK)
        return 1;
    if (p >= 0 && cfg.player[p].has_mapping)
        return 0;
    return index <= SDL_CONTROLLER_BUTTON_Y || index == SDL_CONTROLLER_BUTTON_START ||
           (index >= SDL_CONTROLLER_BUTTON_RIGHTSTICK && index <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
}

void ob_input_poll(void)
{
    int p, a;

    if (need_enum)
        enumerate_devices();

    fast_forward_pressed = 0;
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        uint32_t acts;
        uint16_t bits;
        int dz = cfg.player[p].deadzone >= 0 ? cfg.player[p].deadzone : DEFAULT_DEADZONE;

        raw_actions[p] = acts = player_actions(p);
        bits = actions_to_retro(acts) | extra_retro(p);
        /* diagnostics (and tests): what the game is given, when it changes */
        if (bits != retro_buttons[p] && getenv("ROMSETBOR_INPUT_LOG"))
            fprintf(stderr, "input: P%d buttons %04x\n", p + 1, bits);
        retro_buttons[p] = bits;

        if (cfg.player[p].fast_forward.count &&
            any_binding(&cfg.player[p].fast_forward, player_device[p], dz, FOR_HOST))
            fast_forward_pressed = 1;

        for (a = 0; a < OB_ACTION_COUNT; a++)
        {
            uint32_t mask = OB_ACTION_BIT(a);
            if ((acts & mask) && !(prev_actions[p] & mask))
                log_action(p, a);
        }
        prev_actions[p] = acts;

        update_analog(p);
    }
}

uint16_t ob_input_buttons(int port)
{
    if (port < 0 || port >= MAX_PLAYERS)
        return 0;
    return retro_buttons[port];
}

int16_t ob_input_axis(int port, int axis)
{
    if (port < 0 || port >= MAX_PLAYERS)
        return 0;
    return analog_value[port][axis == RETRO_DEVICE_ID_ANALOG_X ? 0 : 1];
}

int ob_input_rumble(int port, uint16_t strong, uint16_t weak)
{
    int idx;
    if (port < 0 || port >= MAX_PLAYERS)
        return 0;
    idx = player_device[port];
    if (idx < 0 || idx >= device_count)
        return 0;
    if (devices[idx].is_gc && devices[idx].gc)
        return SDL_GameControllerRumble(devices[idx].gc, strong, weak, 5000) == 0;
    return 0;
}

int ob_input_fast_forward(void)
{
    return fast_forward_pressed;
}

int ob_input_device_count(void)
{
    return device_count;
}

const ob_pad_info *ob_input_device(int index)
{
    static ob_pad_info info;
    if (index < 0 || index >= device_count)
        return NULL;
    info.present = devices[index].present;
    info.is_gc = devices[index].is_gc;
    info.player = devices[index].player;
    info.duplicate_of = devices[index].duplicate_of;
    info.name = devices[index].name;
    info.guid = devices[index].guid;
    info.buttons = devices[index].buttons;
    info.axes = devices[index].axes;
    info.hats = devices[index].hats;
    return &info;
}

int ob_input_player_device(int port)
{
    if (port < 0 || port >= MAX_PLAYERS)
        return -1;
    return player_device[port];
}

static void json_string(FILE *out, const char *s)
{
    fputc('"', out);
    for (; s && *s; s++)
    {
        unsigned char c = (unsigned char)*s;
        switch (c)
        {
        case '"':  fputs("\\\"", out); break;
        case '\\': fputs("\\\\", out); break;
        case '\b': fputs("\\b", out); break;
        case '\f': fputs("\\f", out); break;
        case '\n': fputs("\\n", out); break;
        case '\r': fputs("\\r", out); break;
        case '\t': fputs("\\t", out); break;
        default:
            if (c < 0x20)
                fprintf(out, "\\u%04x", c);
            else
                fputc(c, out);
        }
    }
    fputc('"', out);
}

void ob_input_print_json(FILE *out)
{
    int i;
    fprintf(out, "[\n");
    for (i = 0; i < device_count; i++)
    {
        const device_t *d = &devices[i];
        fprintf(out, "  {\"index\":%d,\"name\":", i);
        json_string(out, d->name);
        fprintf(out, ",\"guid\":");
        json_string(out, d->guid);
        fprintf(out, ",\"type\":\"%s\",\"buttons\":%d,\"axes\":%d,\"hats\":%d",
                d->is_gc ? "gamecontroller" : "joystick",
                d->buttons, d->axes, d->hats);
        if (d->duplicate_of >= 0)
            fprintf(out, ",\"duplicate_of\":%d", d->duplicate_of);
        if (d->player >= 0)
            fprintf(out, ",\"player\":%d", d->player + 1);
        fprintf(out, "}%s\n", i + 1 < device_count ? "," : "");
    }
    fprintf(out, "]\n");
}

int ob_input_log_text(int port, char *buf, int size)
{
    static const char *short_name[OB_ACTION_COUNT] = {
        "U", "D", "L", "R", "A", "A2", "A3", "A4", "J", "S", "ST", "SH"
    };
    int i, n = 0;

    if (!buf || size <= 0 || port < 0 || port >= MAX_PLAYERS)
        return 0;
    buf[0] = 0;
    for (i = 0; i < input_log_count[port]; i++)
    {
        int a = input_log[port][i];
        const char *s = (a >= 0 && a < OB_ACTION_COUNT) ? short_name[a] : "?";
        n += snprintf(buf + n, (size_t)(size - n), "%s%s", n ? " " : "", s);
        if (n >= size - 1)
            break;
    }
    return input_log_count[port];
}

/* ---------------------------------------------------------------- pad test */

static void raw_state_text(const device_t *d, char *out, size_t size)
{
    int i, n = 0;
    n += snprintf(out + n, size - (size_t)n, "buttons:");
    if (!d->buttons)
        n += snprintf(out + n, size - (size_t)n, " -");
    for (i = 0; i < d->buttons && n < (int)size - 8; i++)
        if (SDL_JoystickGetButton(d->joy, i))
            n += snprintf(out + n, size - (size_t)n, " %d", i);
    n += snprintf(out + n, size - (size_t)n, "  axes:");
    if (!d->axes)
        n += snprintf(out + n, size - (size_t)n, " -");
    for (i = 0; i < d->axes && n < (int)size - 16; i++)
    {
        int v = SDL_JoystickGetAxis(d->joy, i);
        if (v)
            n += snprintf(out + n, size - (size_t)n, " %d=%d", i, v);
    }
    n += snprintf(out + n, size - (size_t)n, "  hats:");
    if (!d->hats)
        n += snprintf(out + n, size - (size_t)n, " -");
    for (i = 0; i < d->hats && n < (int)size - 16; i++)
    {
        int v = SDL_JoystickGetHat(d->joy, i);
        if (v)
            n += snprintf(out + n, size - (size_t)n, " %d=%s%s%s%s", i,
                          (v & SDL_HAT_UP) ? "U" : "",
                          (v & SDL_HAT_DOWN) ? "D" : "",
                          (v & SDL_HAT_LEFT) ? "L" : "",
                          (v & SDL_HAT_RIGHT) ? "R" : "");
    }
}

static void action_state_text(int p, char *out, size_t size)
{
    uint32_t a = raw_actions[p];
    int i, n = 0;
    n += snprintf(out + n, size - (size_t)n, "player %d actions:", p + 1);
    if (!a)
        n += snprintf(out + n, size - (size_t)n, " -");
    for (i = 0; i < OB_ACTION_COUNT; i++)
        if (a & OB_ACTION_BIT(i))
            n += snprintf(out + n, size - (size_t)n, " %s", ob_action_name(i));
    n += snprintf(out + n, size - (size_t)n, "  retro:%04X", retro_buttons[p]);
}

int ob_input_pad_test(SDL_Window *window, SDL_Renderer *renderer)
{
    int w = 960, h = 640;
    ob_overlay ov;
    int running = 1;

    if (!renderer)
        return 1;
    SDL_SetWindowSize(window, w, h);
    SDL_SetWindowTitle(window, "RomsetBOR pad test - Esc to exit");
    if (!ob_overlay_init(&ov, renderer) || !ob_overlay_resize(&ov, w, h))
    {
        fprintf(stderr, "pad-test: cannot create overlay\n");
        return 1;
    }

    while (running)
    {
        SDL_Event e;
        int y = 4, i;

        while (SDL_PollEvent(&e))
        {
            if (e.type == SDL_QUIT)
                running = 0;
            else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)
                running = 0;
            ob_input_handle_event(&e);
        }
        ob_input_poll();

        ob_overlay_clear(&ov);
        ob_overlay_rect(&ov, 0, 0, w, h, 0xF0101010);
        ob_overlay_text(&ov, 6, y, "RomsetBOR pad test  -  Esc to exit", 0xFF80FF80, 1);
        y += 10;
        {
            char line[300];
            snprintf(line, sizeof(line), "controls: %.*s", (int)sizeof(line) - 12,
                     ob_input_controls_path());
            ob_overlay_text(&ov, 6, y, line, 0xFFC0C0C0, 1);
            y += 9;
        }
        for (i = 0; i < device_count && i < 8; i++)
        {
            const device_t *d = &devices[i];
            char line[600];

            snprintf(line, sizeof(line), "[%d] %s  %s%s", i,
                     d->is_gc ? "gamecontroller" : "joystick",
                     d->name, d->duplicate_of >= 0 ? "  (duplicate, ignored)" : "");
            ob_overlay_text(&ov, 6, y, line, 0xFFFFFF80, 1);
            y += 8;
            snprintf(line, sizeof(line), "    guid %s  btns %d axes %d hats %d%s",
                     d->guid, d->buttons, d->axes, d->hats,
                     d->player >= 0 ? "  assigned" : "");
            ob_overlay_text(&ov, 6, y, line, 0xFF909090, 1);
            y += 8;
            raw_state_text(d, line, sizeof(line));
            ob_overlay_text(&ov, 6, y, line, 0xFFE0E0E0, 1);
            y += 8;
            if (d->player >= 0)
            {
                action_state_text(d->player, line, sizeof(line));
                ob_overlay_text(&ov, 6, y, line, 0xFF80C0FF, 1);
                y += 8;
            }
            y += 4;
            if (y > h - 40)
                break;
        }
        if (!device_count)
            ob_overlay_text(&ov, 6, y, "No joystick or game controller detected.", 0xFFFF8080, 1);
        else if (device_count > 8)
        {
            char line[80];
            snprintf(line, sizeof(line), "... %d more devices", device_count - 8);
            ob_overlay_text(&ov, 6, y, line, 0xFF909090, 1);
        }
        ob_overlay_present(&ov);
        SDL_Delay(16);
    }

    ob_overlay_free(&ov);
    return 0;
}
