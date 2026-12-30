/*
 * Gamepad shortcuts for the standalone program: every function key can also be
 * used from a pad (docs/gamepad-shortcuts.md). libretro does not use this.
 */

#ifndef OB_HOTKEYS_H
#define OB_HOTKEYS_H

#include <SDL.h>

#include "overlay.h"

enum
{
    HK_MENU, HK_INPUTS, HK_SHADER_NEXT, HK_SHADER_TOGGLE, HK_SAVE, HK_SLOT, HK_LOAD,
    HK_RECORD, HK_FULLSCREEN, HK_SCREENSHOT, HK_FAST_FORWARD, HK_REWIND, HK_QUIT,
    HK_COUNT
};

/* A control of a pad. Same names as romsetbor_controls.ini bindings. */
enum { HK_NONE = 0, HK_GC_BUTTON, HK_GC_AXIS, HK_JS_BUTTON, HK_JS_AXIS, HK_JS_HAT };

/* Menu input from a pad while the F1 menu is open. */
enum
{
    HK_NAV_UP = 1 << 0, HK_NAV_DOWN = 1 << 1, HK_NAV_LEFT = 1 << 2, HK_NAV_RIGHT = 1 << 3,
    HK_NAV_OK = 1 << 4, HK_NAV_BACK = 1 << 5, HK_NAV_CLEAR = 1 << 6,
    HK_NAV_PAGEUP = 1 << 7, HK_NAV_PAGEDOWN = 1 << 8, HK_NAV_CLOSE = 1 << 9,
    HK_NAV_TAB_PREV = 1 << 10, HK_NAV_TAB_NEXT = 1 << 11   /* LB / RB, joystick 4 / 5 */
};

/* A "pad_..." line of romsetbor.ini (key with underscores). */
void hk_config_set(const char *key, const char *value);
/* Where changes made in the F1 page are written. */
void hk_config_path(const char *path);
/* Automation runs: no shortcuts, every button reaches the game as before. */
void hk_set_enabled(int enabled);

/* The config name of a function, e.g. "save_state". */
const char *hk_name(int function);

/* 1 unless switched off. */
int hk_active(void);

/* Once per host frame, before ob_input_poll(). */
void hk_update(int menu_open);
/* Functions triggered by this update, one bit per HK_*. */
unsigned hk_pressed(void);
/* 1 while the shortcut for a held function (fast-forward, rewind) is down. */
int hk_held(int function);
/* HK_NAV_* of this update (only when menu_open). */
unsigned hk_nav(void);
/* Text to show while a "hold" shortcut is counting down, or NULL. */
const char *hk_hold_hint(void);
/* Buttons held now stay away from the game until they are released. */
void hk_latch(void);

/* Used by input.c: the value of a control as it should be seen.
 * for_game: by the game; else by the host's own fast_forward= binding. */
int hk_filter(SDL_JoystickID id, int type, int index, int dir, int raw, int for_game);

/* The F1 "Gamepad shortcuts" page. */
void hk_page_open(void);
/* 0 when the page asked to be left. */
int hk_page_key(SDL_Keycode sym);
int hk_page_nav(unsigned nav);
int hk_page_capturing(void);
/* Draws the page body inside x,y,width,height at an integer scale. */
void hk_page_draw(ob_overlay *overlay, int x, int y, int width, int height, int scale);
void hk_page_set_key_names(const char *fast_forward_key, const char *rewind_key);

#endif
