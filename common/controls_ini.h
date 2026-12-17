/*
 * FartsBOR - romsetbor_controls.ini parser and action model.
 *
 * The parser is deliberately free of SDL: it is shared by the standalone
 * host (which evaluates the bindings against SDL devices) and can be used by
 * diagnostics tools. Bindings are plain descriptions ("gc:a", "button:3",
 * "axis:2-", "hat:0:up", "key:z").
 */

#ifndef OB_CONTROLS_INI_H
#define OB_CONTROLS_INI_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OB_CTRL_MAX_PLAYERS       4
#define OB_CTRL_MAX_BINDINGS      4
#define OB_CTRL_MAX_MACROS        8
#define OB_CTRL_MAX_MACRO_STEPS   16

/* OpenBOR actions a binding can produce. */
typedef enum
{
    OB_ACTION_UP = 0,
    OB_ACTION_DOWN,
    OB_ACTION_LEFT,
    OB_ACTION_RIGHT,
    OB_ACTION_ATTACK,
    OB_ACTION_ATTACK2,
    OB_ACTION_ATTACK3,
    OB_ACTION_ATTACK4,
    OB_ACTION_JUMP,
    OB_ACTION_SPECIAL,
    OB_ACTION_START,
    OB_ACTION_SCREENSHOT,
    OB_ACTION_EXIT,
    OB_ACTION_COUNT
} ob_action;

/* Action bitmask (bit = ob_action). */
#define OB_ACTION_BIT(a) (1u << (unsigned)(a))

/* Binding types. */
typedef enum
{
    OB_BIND_NONE = 0,
    OB_BIND_GC_BUTTON,   /* index = SDL_GameControllerButton */
    OB_BIND_GC_AXIS,     /* index = SDL_GameControllerAxis, dir = +1/-1 */
    OB_BIND_JS_BUTTON,   /* index = raw joystick button */
    OB_BIND_JS_AXIS,     /* index = raw joystick axis, dir = +1/-1 */
    OB_BIND_JS_HAT,      /* index = raw hat, dir = SDL_HAT_* bit */
    OB_BIND_KEY          /* index = cached SDL keycode, text = key name */
} ob_bind_type;

typedef struct
{
    int type;
    int index;
    int dir;
    char text[64];       /* original source or key name */
} ob_binding;

typedef struct
{
    int count;
    ob_binding bind[OB_CTRL_MAX_BINDINGS];
} ob_action_binding;

typedef struct
{
    int action;
    int start;           /* frame offset from the macro trigger */
    int hold;            /* number of frames the action is held (default 2) */
} ob_macro_step;

typedef struct
{
    int used;
    char name[32];
    ob_action_binding trigger;
    int step_count;
    ob_macro_step step[OB_CTRL_MAX_MACRO_STEPS];
} ob_macro;

typedef struct
{
    char guid[40];       /* normalised: 32 lower-case hex digits */
    char name[128];      /* optional device name */
    int has_guid;
    int deadzone;        /* -1 = unspecified, otherwise 0..32767 */
    int analog_dpad;     /* -1 = unspecified, 0 = off, 1 = on */
    int has_mapping;     /* at least one action binding was set */

    ob_action_binding action[OB_ACTION_COUNT];
    ob_action_binding fast_forward;  /* host fast-forward, not an OpenBOR action */
    int macro_count;
    ob_macro macro[OB_CTRL_MAX_MACROS];
} ob_player_controls;

typedef struct
{
    int loaded;
    char path[1024];
    char error[256];
    ob_player_controls player[OB_CTRL_MAX_PLAYERS];
} ob_controls;

/* Reset to "no file, no bindings". */
void ob_controls_init(ob_controls *cfg);

/* Load and parse a file. Returns 1 on success, 0 on failure (cfg->error is
 * set). A missing file is not an error: returns 0, loaded stays 0. */
int ob_controls_load(ob_controls *cfg, const char *path);

/* Parse one binding expression ("gc:a", "axis:2-", "hat:0:up", "key:z",
 * "button:3", "none"). Returns 1 on success. */
int ob_controls_parse_binding(const char *text, ob_binding *out);

/* Human-readable action name ("up", "attack2", ...). */
const char *ob_action_name(int action);

/* Normalise an SDL GUID string to 32 lower-case hex digits. Returns 1 if at
 * least one hex digit was found. */
int ob_controls_normalize_guid(const char *in, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif
