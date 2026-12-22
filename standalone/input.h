/*
 * Standalone host input: SDL controller database, GameController and raw
 * joystick devices, romsetbor_controls.ini, hot-plug, diagnostics.
 */

#ifndef OB_INPUT_H
#define OB_INPUT_H

#include <stdint.h>
#include <stdio.h>
#include <SDL.h>

#include "controls_ini.h"

typedef struct
{
    int present;
    int is_gc;
    int player;          /* assigned player slot, -1 = none */
    int duplicate_of;    /* preferred device index with the same identity, or -1 */
    const char *name;
    const char *guid;
    int buttons;
    int axes;
    int hats;
} ob_pad_info;

/* Loads the controller database and the controls file, opens devices.
 * controls_path may be NULL for "next to save_dir".
 * analog_default is the --no-analog state (1 = analog moves the D-pad). */
int ob_input_init(const char *save_dir, const char *controls_path, int analog_default);
void ob_input_shutdown(void);

void ob_input_handle_event(const SDL_Event *event);
void ob_input_poll(void);

/* Open handles of a device (for the gamepad shortcuts); 0 if none. */
int ob_input_device_handles(int index, SDL_GameController **gc, SDL_Joystick **joy);
/* Picks up plugged and unplugged pads; ob_input_poll() does it too. */
void ob_input_refresh(void);
/* 1 if the game, or the controls file, uses this control of this pad.
 * type, index, dir as in hotkeys.h. */
int ob_input_control_used_by_game(SDL_JoystickID id, int type, int index, int dir);

/* RetroPad buttons for one player (bit = RETRO_DEVICE_ID_JOYPAD_*). */
uint16_t ob_input_buttons(int port);
/* Left analog stick, already gated by the player's analog settings. */
int16_t ob_input_axis(int port, int axis); /* axis: RETRO_DEVICE_ID_ANALOG_X/Y */

int ob_input_rumble(int port, uint16_t strong, uint16_t weak);

/* Host fast-forward binding from romsetbor_controls.ini (fast_forward=...). */
int ob_input_fast_forward(void);

/* 1 while this player's Exit game combo (default Select+Start) is held. */
int ob_input_exit_game(int port);

int ob_input_device_count(void);
const ob_pad_info *ob_input_device(int index);
int ob_input_player_device(int port);

const char *ob_input_controls_path(void);

/* JSON to stdout, as used by --list-pads. */
void ob_input_print_json(FILE *out);

/* Last inputs per player, newest last, abbreviated ("U D A A2"). */
int ob_input_log_text(int port, char *buf, int size);

/* Blocking diagnostics window loop; returns when Esc/quit. */
int ob_input_pad_test(SDL_Window *window, SDL_Renderer *renderer);

#endif
