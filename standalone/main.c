/*
 * RomsetBOR (OpenBOR multi-engine) standalone: the libretro core linked into a
 * small SDL2 host (window, audio, keyboard and game controllers), no frontend
 * needed. The host answers the core's environment calls itself, so the game
 * runs exactly as in the core; the engine version is chosen on the command
 * line (core option "openbor_engine").
 *
 *   romsetbor [options] <game.pak>
 *
 *   --engine <name>   auto (default: the pak's file-name tag, then detection)
 *                     or one of --list-engines
 *   --list-engines    print the engine versions built in
 *   --list-pads       print the connected pads as JSON and exit
 *   --pad-test        open a live input diagnostics window (Esc exits)
 *   --controls <file> controller mapping file (default:
 *                     <save dir>/romsetbor_controls.ini)
 *   --fullscreen      start in fullscreen (F11 / Alt+Enter toggle)
 *   --scale <n>       window size: n x the game's resolution (default 2)
 *   --gamma <n>       OpenBOR gamma, -255 ... 255 (default 0)
 *   --no-analog       the left stick does not move like the D-pad
 *   --no-rumble       no controller rumble
 *   --save-dir <dir>  where OpenBOR/ (settings, saves, logs) is written
 *                     (default: next to the executable)
 *
 * Keys (player 1, RetroArch's defaults): arrows = D-pad, Z = B, X = A,
 * A = Y, S = X, Q = L, W = R, Enter = Start, Right Shift = Select;
 * Esc quits. Game controllers are players 1-4 in connection order unless the
 * controls file locks them to GUIDs. Raw joysticks (arcade encoders, generic
 * pads that SDL does not recognise as GameControllers) are used when the
 * controls file defines their buttons/axes/hats.
 *
 * In-game helpers: F1 pauses and shows the current character's move list,
 * F2 toggles the last-input strip, 1-4 select the player on the F1 overlay.
 *
 * Build: make standalone (see the Makefile).
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#endif

#include "libretro.h"
#include "fb_trace.h"
#include "fb_host.h"
#include "input.h"
#include "overlay.h"
#include "menu_theme.h"
#include "gl_video.h"
#include "capture.h"
#include "video_record.h"
#include "asset_extract.h"
#include "gameinfo.h"
#include "move_input.h"
#include "gameinfo_extract.h"
#include "detect_build.h"
#include "known_games.h"
#include "game_db.h"
#include "save_choice.h"
#include "save_prompt.h"
#include "hotkeys.h"
#include "detect.h"
#include "gameplay_test.h"
#include "self_update.h"
#include "fb_savestate.h"
#include "fb_licenses.h"
#include "fb_content.h"
#include "../common/ob_json.h"

#define MAX_PORTS 4
#ifndef ROMSETBOR_VERSION
#define ROMSETBOR_VERSION "1.0 beta 9"
#endif

/* Self-update is compiled out of non-Windows builds (Windows only). */
#ifdef _WIN32
#define ROMSETBOR_SELF_UPDATE 1
#else
#define ROMSETBOR_SELF_UPDATE 0
#endif

static char opt_engine[64] = "auto";
static int opt_known_games = 1;
static int opt_save_question = SC_ASK;  /* save_state_question= */
static int opt_fullscreen = 0;
static int opt_scale = 2;
static char opt_gamma[16] = "0";
static int opt_analog = 1;
static int opt_rumble = 1;
static char save_dir[1024];
static char opt_controls[1024];
static char opt_config[1024];
static int opt_allow_cheats;
static int opt_skip_intro;
static int opt_auto_start;
static char opt_ff_key[64] = "Tab";
static int opt_ff_speed = 4;
static int opt_ff_toggle;
static int opt_ff_allow_automation;
static int opt_netplay;
static int opt_attract;
static int opt_replay;
static int opt_quick_exit;
static char opt_quick_exit_key[64] = "Esc";
static int opt_rewind;
static char opt_rewind_key[64] = "Backspace";
static int opt_state_slot = 1;
static int state_slot = 1;
static int f1_selected;
static int f1_pad_used;          /* the menu was last driven with a pad */

/* Optional automated state test script (ROMSETBOR_STATE_TEST):
 * "frame:op[:arg];..." where op is save/load/slot/hash/quit/rewind_on/
 * rewind_off/rewind_hold_on/rewind_hold_off. Used by the test suite. */
typedef struct state_test_step { long frame; char op[24]; int arg; int done; } state_test_step;
static state_test_step state_test_steps[1024];
static int state_test_count;
static int state_test_rewind_hold;
/* Optional test hook (ROMSETBOR_TEST_WEAPON=<token>): give that weapon item
 * token to player 1 once a live player exists (0 = None). Used by the test
 * suite. */
static int test_weapon_checked;
static int test_weapon_done;
static int test_weapon_slot = -1;
static int opt_skip_outro;
static int opt_skip_endings;
static int opt_check_updates_at_startup;
static int opt_cheat_lives;
static int opt_cheat_credits;
static int opt_cheat_health;
static int opt_cheat_onehit;
static int opt_cheat_ammo;
static int opt_cheat_special;
static int opt_unlock_secrets;
static int opt_saves_with_game;
static char opt_start_as[64];
static char opt_cheat_status[1024];
static char opt_macros[1024];
static int opt_macro_test;
static char opt_list_chars_path[2048];
static int list_chars_mode;
static int licenses_mode;
static char opt_translation[1024];
static char opt_dump_text[1024];

static char opt_video_driver[16] = "auto";
static char opt_shader[1024];
static char opt_shader_preset[128];
static char opt_scale_mode[32] = "fit";
static char opt_aspect[32] = "original";
static int opt_shader_auto;
static char opt_preview_in[1024];
static char opt_preview_preset[256];
static char opt_preview_out[1024];
static int opt_preview_w, opt_preview_h;
static int preview_mode;

static int use_gl;
static int shader_enabled = 1;
static int scale_mode_enum = GLV_SCALE_FIT;
static int aspect_mode_enum = GLV_ASPECT_ORIGINAL;
static int aspect_custom_w = 4, aspect_custom_h = 3;
static char notice_text[160];
static Uint32 notice_until;

static char opt_capture_dir[1024];
static char opt_auto_capture[256];
static int opt_capture_play_seconds = 20;
static int opt_capture_timeout = 90;
static int opt_capture_timeout_set;
static int opt_capture_gameover_timeout = 30;
static int opt_capture_max_seconds = 180;
static int opt_capture_force_gameover;
static int opt_capture_exit;
static int opt_capture_shader;
static char opt_ffmpeg[1024];
static int opt_auto_clip_seconds;
static int opt_auto_clip_gameplay;
static int opt_record_shader;
static int opt_capture_mute = 1;
static int opt_capture_audio = 1;

static uint16_t synthetic_buttons[MAX_PORTS];
/* Extra buttons injected only by ROMSETBOR_STATE_TEST (hidden-window tests). */
static uint16_t state_test_buttons[MAX_PORTS];
static unsigned capture_request_mask;
static unsigned capture_done_mask;
static int capture_state;
static int capture_state_frames;
/* The interaction bots must not press buttons while the engine is still
 * loading models. A Start/Attack press during loading is handled by some mods'
 * loading scripts and can abort the model cache (for example Final Fight Gold
 * Plus LNS: "Invalid animation name" in zang.txt). The log's model/menu
 * completion line is the signal; a long timeout covers mods that log none. */
static int engine_input_ready;
static int engine_input_was_ready;
static int engine_loading_pending;
static int capture_gameplay_frames;
static int capture_total_frames;
static int capture_finished;
static int capture_force_gameover_sent;
static int capture_force_gameover_frames;
static long engine_frames;

/* Real gameplay detection info for the current frame. */
static fb_capture_info capture_info;
static int capture_info_valid;
static int capture_gameplay_frames;
static int capture_fight_frames;
static int capture_gameplay_seen;
static int capture_auto_start_on;
static int capture_state_seen_mask;
static char capture_tracked_level[128];
static fb_capture_info capture_last_ready;
static int capture_have_last_ready;
static Uint32 capture_fight_start_tick;
static Uint32 capture_track_base_tick;   /* first tick the capture tracker saw */
static int capture_track_base_set;
static int capture_first_fight_ms = -1;
static int capture_tutorial_seen;
static int capture_training_level_seen;
static int capture_fight_traced;

static int auto_clip_done;
static int auto_clip_started;
static int auto_clip_frames;
static int record_width, record_height;
static int record_fps = 60;
static int record_started_frame;

static char opt_extract_src[1024];
static char opt_extract_out[1024];
static int extract_mode;

static char opt_gameinfo_src[2048];
static char opt_gameinfo_library[2048];
static char opt_gameinfo_out[2048];
static char opt_gameinfo_data[2048];
static char opt_gameinfo_stats[2048];
static char opt_gameinfo_dir[2048];
static int opt_gameinfo_force;
static int gameinfo_mode;   /* 1 single, 2 all */

static char opt_detect_path[2048];
static char opt_detect_out[2048];
static int detect_mode;
static int detect_batch_mode;
static int opt_auto_legacy;
static char opt_gameplay_test[1024];
static int opt_gameplay_seconds = 60;
static int opt_gameplay_exit;
static int opt_gameplay_stop_after_fight = -1;

static SDL_Keycode ff_keycode = SDLK_UNKNOWN;
static SDL_Keycode quick_exit_keycode = SDLK_ESCAPE;
static SDL_Keycode rewind_keycode = SDLK_BACKSPACE;
static int ff_latched;
static int ff_prev;
static int ff_active;                   /* effective fast-forward this host frame */
static int ff_skip_present;             /* skip intermediate frames while FF runs */
static int ff_blocked_logged;
static long g_host_frame;
static Uint32 quick_combo_start;
static int audio_suppressed;

/* Optional automated fast-forward test script (ROMSETBOR_FF_TEST):
 * "frame:op[:arg];..." with ops mark/speed/hold_on/hold_off/quit. */
typedef struct ff_test_step
{
    long frame;
    char op[16];
    int arg;
    int done;
} ff_test_step;
#define FF_TEST_MAX_STEPS 64
static ff_test_step ff_test_steps[FF_TEST_MAX_STEPS];
static int ff_test_count;
static int ff_test_hold;

static char engine_values[2048];       /* "a|b|c" of the core's openbor_engine option */

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static int tex_w, tex_h;
static SDL_AudioDeviceID audio_dev;
static int audio_rate = 44100;
static double core_fps = 60.0;
static int quit;

static ob_overlay overlay;
static int overlay_moves;
static int overlay_inputs;
static int overlay_player;
static char move_text[16384];
static int f1_page;              /* 0 tabbed menu (Game/Cheats/System), 1 Moves, 2 Controls */
static int f1_move_scroll;
static int f1_move_char;
static gi_info f1_info;
static int f1_info_loaded;
static char f1_key[1200];
static char f1_info_dir[2048];
static char f1_lines[768][160];
static int f1_line_count;
static char f1_title[160];
static char game_arg_path[2048];

/* Self-update menu state (only shown when not launched from Romset Studio). */
typedef enum
{
    UM_PAGE_MENU = 0,
    UM_PAGE_INFO,
    UM_PAGE_CONFIRM,
    UM_PAGE_ERROR,
    UM_PAGE_ROLLBACK_CONFIRM
} UpdateMenuPage;

static int update_menu_selected;
static UpdateMenuPage update_menu_page;
static int update_menu_yes;
static SuCheck update_menu_check;
static int update_menu_check_valid;
static char update_menu_message[1024];
static char update_exe_dir[1024];
static char update_start_latest[128];
static int update_start_available;
/* Newest update backup name. Refreshed when the menu opens and after an
 * update or rollback, so the System tab does not scan the folder every frame. */
static char rollback_backup[256];

static void refresh_rollback_backup(void)
{
    rollback_backup[0] = 0;
    su_latest_backup_name(update_exe_dir, rollback_backup, sizeof(rollback_backup));
}
static int g_argc;
static char **g_argv;

/* ------------------------------------------------------------------ log */

static void RETRO_CALLCONV log_cb(enum retro_log_level level, const char *fmt, ...)
{
    va_list ap;
    char line[4096];

    if (level == RETRO_LOG_DEBUG)
        return;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    fputs(line, stderr);
    gameplay_test_log(line);
    if (!engine_input_ready)
    {
        if (strstr(line, "Level Loaded") || strstr(line, "Level Loading") ||
            ((strstr(line, "Loading models") || strstr(line, "Loading menu")) && strstr(line, "Done")))
            engine_input_ready = 1;
        else if (strstr(line, "Loading models") || strstr(line, "Loading menu"))
            engine_loading_pending = 1;
        else if (engine_loading_pending && strstr(line, "Done"))
        {
            engine_loading_pending = 0;
            engine_input_ready = 1;
        }
    }
}

/* --------------------------------------------------------------- rumble */

static bool RETRO_CALLCONV rumble_cb(unsigned port, enum retro_rumble_effect effect, uint16_t strength)
{
    static uint16_t strong[MAX_PORTS], weak[MAX_PORTS];

    if (port >= MAX_PORTS || !opt_rumble)
        return false;
    if (effect == RETRO_RUMBLE_STRONG)
        strong[port] = strength;
    else
        weak[port] = strength;
    return ob_input_rumble((int)port, strong[port], weak[port]) != 0;
}

/* ---------------------------------------------------------- environment */

static void set_geometry(unsigned w, unsigned h)
{
    if (use_gl)
    {
        if ((int)w == tex_w && (int)h == tex_h)
            return;
        tex_w = (int)w;
        tex_h = (int)h;
        gl_video_set_source_size((int)w, (int)h);
        if (!opt_fullscreen)
            SDL_SetWindowSize(window, (int)w * opt_scale, (int)h * opt_scale);
        return;
    }
    if ((int)w == tex_w && (int)h == tex_h && texture)
        return;
    if (texture)
        SDL_DestroyTexture(texture);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
    tex_w = (int)w;
    tex_h = (int)h;
    SDL_RenderSetLogicalSize(renderer, (int)w, (int)h);
    if (!opt_fullscreen)
        SDL_SetWindowSize(window, (int)w * opt_scale, (int)h * opt_scale);
}

static bool RETRO_CALLCONV environment_cb(unsigned cmd, void *data)
{
    switch (cmd)
    {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((struct retro_log_callback *)data)->log = log_cb;
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool *)data = true;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char **)data = save_dir;
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES:
    {
        const struct retro_variable *v;
        for (v = (const struct retro_variable *)data; v->key; v++)
            if (!strcmp(v->key, "openbor_engine"))
            {
                const char *p = strchr(v->value, ';');
                snprintf(engine_values, sizeof(engine_values), "%s", p ? p + 2 : v->value);
            }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE:
    {
        struct retro_variable *v = (struct retro_variable *)data;
        if (!strcmp(v->key, "openbor_engine"))
            v->value = opt_engine;
        else if (!strcmp(v->key, "openbor_analog"))
            /* The host applies the analog setting per player (controls file
             * analog_dpad and --no-analog); the core always asks the host for
             * the analog state and the host returns 0 when it is disabled. */
            v->value = "enabled";
        else if (!strcmp(v->key, "openbor_rumble"))
            v->value = opt_rumble ? "enabled" : "disabled";
        else if (!strcmp(v->key, "openbor_gamma"))
            v->value = opt_gamma;
        else
            return false;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE:
        ((struct retro_rumble_interface *)data)->set_rumble_state = rumble_cb;
        return true;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
    {
        const struct retro_system_av_info *av = (const struct retro_system_av_info *)data;
        core_fps = av->timing.fps > 0 ? av->timing.fps : 60.0;
        set_geometry(av->geometry.base_width, av->geometry.base_height);
        return true;
    }
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
    {
        const struct retro_game_geometry *g = (const struct retro_game_geometry *)data;
        set_geometry(g->base_width, g->base_height);
        return true;
    }
    case RETRO_ENVIRONMENT_SET_MESSAGE:
    {
        const char *m = ((const struct retro_message *)data)->msg;
        fprintf(stderr, "%s\n", m ? m : "");
        if (m)
        {
            snprintf(notice_text, sizeof(notice_text), "%s", m);
            notice_until = SDL_GetTicks() + 3000;
        }
        return true;
    }
    case RETRO_ENVIRONMENT_SHUTDOWN:
        quit = 1;
        return true;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
        return true;
    default:
        return false;
    }
}

/* ---------------------------------------------------------------- video */

static void render_game(void)
{
    SDL_RenderClear(renderer);
    if (texture)
        SDL_RenderCopy(renderer, texture, NULL, NULL);
}

static void present_native_frame(void)
{
    const uint32_t *fb;
    int w = 0, h = 0;
    fb = fartsbor_native_frame(&w, &h);
    if (!fb || w <= 0 || h <= 0)
        return;
    if (use_gl)
    {
        set_geometry((unsigned)w, (unsigned)h);
        gl_video_present(fb, w, h);
    }
    else if (texture)
    {
        if (tex_w != w || tex_h != h)
            set_geometry((unsigned)w, (unsigned)h);
        SDL_UpdateTexture(texture, NULL, fb, w * (int)sizeof(uint32_t));
        render_game();
        SDL_RenderPresent(renderer);
    }
}

static void RETRO_CALLCONV video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (ff_skip_present)
        return;
    if (use_gl)
    {
        if (data)
            set_geometry(w, h);
        gl_video_present(data ? (const uint32_t *)data : NULL, (int)w, (int)h);
        return;
    }
    if (data)
    {
        set_geometry(w, h);
        SDL_UpdateTexture(texture, NULL, data, (int)pitch);
    }
    render_game();
    SDL_RenderPresent(renderer);
}

/* ---------------------------------------------------------------- audio */

static size_t RETRO_CALLCONV audio_batch_cb(const int16_t *data, size_t frames)
{
    int capturing = (capture_request_mask && !capture_finished) || video_record_active();
    static int mute_traced;
    if (audio_suppressed)
        return frames;
    if (opt_capture_mute && capturing && !mute_traced)
    {
        fb_trace("capture: speakers muted while capturing");
        mute_traced = 1;
    }
    if (video_record_active() && !video_record_paused() && data && opt_capture_audio)
        video_record_audio(data, (int)frames);
    if (audio_dev && !(opt_capture_mute && capturing))
        SDL_QueueAudio(audio_dev, data, (Uint32)(frames * 4));
    return frames;
}

static void RETRO_CALLCONV audio_cb(int16_t l, int16_t r)
{
    int16_t s[2] = { l, r };
    audio_batch_cb(s, 1);
}

/* ---------------------------------------------------------------- input */

static void RETRO_CALLCONV input_poll_cb(void) {}

static int16_t RETRO_CALLCONV input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port >= MAX_PORTS)
        return 0;
    if (device == RETRO_DEVICE_JOYPAD)
    {
        uint16_t mask = (uint16_t)(ob_input_buttons((int)port) |
                                   synthetic_buttons[port] |
                                   state_test_buttons[port]);
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
            return (int16_t)mask;
        if (id >= 16)
            return 0;
        return (mask >> id) & 1;
    }
    if (device == RETRO_DEVICE_ANALOG && index == RETRO_DEVICE_INDEX_ANALOG_LEFT)
        return ob_input_axis((int)port, (int)id);
    return 0;
}

/* Raw keyboard state for `key:` macro triggers (SDL key names). */
static int host_macro_key_down(const char *name)
{
    SDL_Keycode kc;
    SDL_Scancode sc;
    const Uint8 *keys;
    if (!name || !name[0])
        return 0;
    kc = SDL_GetKeyFromName(name);
    if (kc == SDLK_UNKNOWN && name[0] && name[1] == 0)
    {
        char low[2];
        low[0] = (char)tolower((unsigned char)name[0]);
        low[1] = 0;
        kc = SDL_GetKeyFromName(low);
    }
    if (kc == SDLK_UNKNOWN)
        return 0;
    sc = SDL_GetScancodeFromKey(kc);
    if (sc == SDL_SCANCODE_UNKNOWN)
        return 0;
    keys = SDL_GetKeyboardState(NULL);
    return keys && keys[sc] ? 1 : 0;
}

static void toggle_fullscreen(void)
{
    opt_fullscreen = !opt_fullscreen;
    SDL_SetWindowFullscreen(window, opt_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

static void set_env_var(const char *name, const char *value)
{
#ifdef _WIN32
    if (name && value)
        _putenv_s(name, value);
#else
    if (name && value)
        setenv(name, value, 1);
#endif
}

static void compute_gameinfo_key(const char *path, char *out, size_t cap)
{
    char full[4096];
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!path || !path[0]) return;
#ifdef _WIN32
    if (!_fullpath(full, path, (int)sizeof(full)))
        snprintf(full, sizeof(full), "%s", path);
#else
    if (!realpath(path, full))
        snprintf(full, sizeof(full), "%s", path);
#endif
    gi_slugify(full, out, cap);
}

static void f1_ascii_copy(const char *src, char *dst, size_t cap)
{
    size_t u = 0;
    const unsigned char *p = (const unsigned char *)(src ? src : "");
    if (!dst || cap == 0) return;
    while (*p && u + 1 < cap)
    {
        unsigned char c = *p++;
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        else if (c >= 0x80) continue; /* skip UTF-8 bytes (ASCII overlay font) */
        else if (c < 0x20) c = ' ';
        dst[u++] = (char)c;
    }
    while (u > 0 && dst[u - 1] == ' ') u--;
    dst[u] = 0;
}

/* Fits src into cols overlay characters: ASCII-copies it and adds "..." when
 * it has to be shortened. Never leaves a line longer than cols. */
static void f1_fit_text(const char *src, int cols, char *out, size_t cap)
{
    char ascii[512];
    int len;

    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (cols <= 0)
        return;
    f1_ascii_copy(src, ascii, sizeof(ascii));
    len = (int)strlen(ascii);
    if (len <= cols)
        snprintf(out, cap, "%s", ascii);
    else if (cols <= 3)
        snprintf(out, cap, "%.*s", cols, ascii);
    else
        snprintf(out, cap, "%.*s...", cols - 3, ascii);
}

/* Word-wraps src into at most maxlines lines of cols characters, joined by
 * '\n'. A word longer than cols is cut and the last line gets "...". */
static int f1_wrap_text(const char *src, int cols, int maxlines, char *out, size_t cap)
{
    char ascii[512];
    char lines[4][256];
    char wrapped[1200];
    const char *p;
    int n = 0, i, len = 0;

    if (out && cap)
        out[0] = 0;
    if (!out || cap == 0)
        return 0;
    if (cols < 4)
        cols = 4;
    if (maxlines < 1)
        maxlines = 1;
    if (maxlines > 4)
        maxlines = 4;
    f1_ascii_copy(src, ascii, sizeof(ascii));
    p = ascii;
    while (*p && n < maxlines)
    {
        int fit = 0, take, j;

        while (*p == ' ')
            p++;
        if (!*p)
            break;
        while (p[fit] && fit < cols)
            fit++;
        if (!p[fit])
            take = fit;
        else
        {
            j = fit;
            while (j > 0 && p[j] != ' ')
                j--;
            take = (j > 0) ? j : fit;
        }
        if (take < 1)
            take = 1;
        if (take > 255)
            take = 255;
        memcpy(lines[n], p, (size_t)take);
        lines[n][take] = 0;
        while (take > 0 && lines[n][take - 1] == ' ')
            lines[n][--take] = 0;
        p += take;
        while (*p == ' ')
            p++;
        n++;
    }
    if (n == maxlines && *p && n > 0)
    {
        int ll = (int)strlen(lines[n - 1]);
        if (cols > 3 && ll >= 3)
        {
            if (ll > cols - 3)
                ll = cols - 3;
            memcpy(lines[n - 1] + ll, "...", 4);
        }
    }
    wrapped[0] = 0;
    for (i = 0; i < n; i++)
    {
        if (i)
        {
            size_t u = strlen(wrapped);
            if (u + 1 < sizeof(wrapped))
            {
                wrapped[u++] = '\n';
                wrapped[u] = 0;
            }
        }
        strncat(wrapped, lines[i], sizeof(wrapped) - strlen(wrapped) - 1);
    }
    snprintf(out, cap, "%s", wrapped);
    len = n;
    return len;
}

static void f1_add_line(const char *text)
{
    char ascii[160];
    if (f1_line_count >= (int)(sizeof(f1_lines) / sizeof(f1_lines[0])))
        return;
    f1_ascii_copy(text, ascii, sizeof(ascii));
    snprintf(f1_lines[f1_line_count], sizeof(f1_lines[0]), "%s", ascii);
    f1_line_count++;
}

static void f1_clamp_scroll(int visible)
{
    int max_scroll;
    if (visible < 1) visible = 1;
    max_scroll = f1_line_count - visible;
    if (max_scroll < 0) max_scroll = 0;
    if (f1_move_scroll > max_scroll) f1_move_scroll = max_scroll;
    if (f1_move_scroll < 0) f1_move_scroll = 0;
}

static void f1_load_info(void)
{
    char dir[2048];
    if (f1_info_loaded)
        return;
    f1_info_loaded = 1;
    gi_info_init(&f1_info);
    if (!opt_gameinfo_dir[0])
    {
        const char *env = getenv("ROMSETBOR_GAMEINFO_DIR");
        if (env && env[0])
            snprintf(opt_gameinfo_dir, sizeof(opt_gameinfo_dir), "%s", env);
    }
    if (!gi_find_info_dir(opt_gameinfo_dir[0] ? opt_gameinfo_dir : NULL,
                          update_exe_dir, dir, sizeof(dir)))
        return;
    snprintf(f1_info_dir, sizeof(f1_info_dir), "%s", dir);
    compute_gameinfo_key(game_arg_path, f1_key, sizeof(f1_key));
    if (f1_key[0] && gi_load(dir, f1_key, &f1_info))
    {
        /* apply any explicit --gameinfo-dir/env for macro lookup too */
        set_env_var("ROMSETBOR_GAMEINFO_DIR", dir);
        set_env_var("ROMSETBOR_GAME_KEY", f1_key);
    }
}

static void f1_build_movelist_lines(void)
{
    int i, j;
    f1_line_count = 0;
    f1_move_scroll = 0;
    f1_title[0] = 0;
    if (f1_info_loaded && f1_info.char_count > 0)
    {
        if (f1_move_char < 0) f1_move_char = 0;
        if (f1_move_char >= f1_info.char_count) f1_move_char = f1_info.char_count - 1;
        {
            const gi_character *ch = &f1_info.characters[f1_move_char];
            char hdr[200];
            snprintf(f1_title, sizeof(f1_title),
                     "MOVE LIST %d/%d  Up/Dn Scroll  L/R Char  F1:resume",
                     f1_move_char + 1, f1_info.char_count);
            snprintf(hdr, sizeof(hdr), "%s (%s) - %d moves%s",
                     ch->name[0] ? ch->name : ch->id, ch->id, ch->move_count,
                     strcmp(ch->id, "general") == 0 ? " [documented]" : "");
            f1_add_line(hdr);
            f1_add_line("");
            for (i = 0; i < ch->move_count; i++)
            {
                const gi_move *m = &ch->moves[i];
                char label[192], line[260];
                if (m->has_name && m->name[0])
                    snprintf(label, sizeof(label), "%s", m->name);
                else
                    mi_auto_label(m->id, m->input, label, sizeof(label));
                snprintf(line, sizeof(line), " %2d. %s  [%s]  %s%s",
                         i + 1, label, m->input[0] ? m->input : "-",
                         m->source[0] ? m->source : "pak",
                         m->needs_check ? " ?" : "");
                f1_add_line(line);
            }
            if (ch->move_count == 0)
                f1_add_line(" (no moves)");
        }
        return;
    }
    /* pak/engine fallback when no info.json is present */
    snprintf(f1_title, sizeof(f1_title),
             "MOVE LIST (pak fallback)  Up/Dn  F1:resume");
    {
        size_t ml = strlen(move_text[0] ? move_text : "Move list not available");
        char *copy = (char *)malloc(ml + 1);
        char *p, *nl;
        if (copy)
        {
            memcpy(copy, move_text[0] ? move_text : "Move list not available", ml + 1);
            p = copy;
            while (p && *p && f1_line_count < 700)
            {
                nl = strchr(p, '\n');
                if (nl) *nl = 0;
                f1_add_line(p);
                p = nl ? nl + 1 : NULL;
            }
            free(copy);
        }
    }
    (void)j;
}

static void f1_initial_character(void)
{
    const char *p;
    char name[128];
    int ci;
    if (!f1_info_loaded || f1_info.char_count <= 0)
        return;
    /* "Player 1: ModelName" from the engine move list selects the same
     * character on the info page when possible. */
    p = strstr(move_text, ": ");
    if (p)
    {
        size_t n = 0;
        p += 2;
        while (*p && *p != '\n' && *p != '\r' && n + 1 < sizeof(name))
            name[n++] = *p++;
        name[n] = 0;
        ci = gi_find_character(&f1_info, name);
        if (ci >= 0)
            f1_move_char = ci;
    }
}

static void refresh_move_list(void)
{
    int n;
    move_text[0] = 0;
    if (!fartsbor_engine_loaded())
        return;
    n = fartsbor_move_list(overlay_player, move_text, (int)sizeof(move_text));
    if (n <= 0)
    {
        if (!move_text[0])
            snprintf(move_text, sizeof(move_text),
                     "Move list not available for engine %s\n(or no player %d character yet)",
                     fartsbor_engine_id(), overlay_player + 1);
    }
    if (f1_page == 1)
        f1_build_movelist_lines();
}

static void apply_shader_selection(int width)
{
    char err[1024] = "";
    const char *chosen = NULL;

    if (!use_gl)
    {
        if (opt_shader[0] || opt_shader_preset[0] || opt_shader_auto)
            fprintf(stderr, "video: shader requested, but the SDL renderer is active\n");
        return;
    }
    gl_video_set_scale_mode(scale_mode_enum);
    gl_video_set_aspect(aspect_mode_enum, aspect_custom_w, aspect_custom_h);
    gl_video_set_enabled(shader_enabled);

    if (opt_shader[0])
        chosen = opt_shader;
    else if (opt_shader_preset[0])
        chosen = opt_shader_preset;
    else if (opt_shader_auto)
    {
        if (width <= 480)
            chosen = "crt-easymode";
        else if (width >= 640)
            chosen = "sharp-bilinear";
        else
            chosen = "xbr-lv2";
    }

    if (!chosen)
    {
        gl_video_set_preset(NULL, err, sizeof(err));
        return;
    }
    if (gl_video_set_preset(chosen, err, sizeof(err)))
    {
        snprintf(notice_text, sizeof(notice_text), "Shader: %.120s", chosen);
        notice_until = SDL_GetTicks() + 3000;
    }
    else
    {
        fprintf(stderr, "video: shader '%s' failed: %s (plain scaling)\n", chosen, err);
        snprintf(notice_text, sizeof(notice_text), "Shader failed: %.110s", chosen);
        notice_until = SDL_GetTicks() + 4000;
    }
}

static int file_readable(const char *path);
static void resolve_ffmpeg(void);

static int auto_clip_pending(void)
{
    return opt_auto_clip_seconds > 0 && !auto_clip_done;
}

static int ex_engaged;
static int opt_explore_extra_seconds; /* added to the time limits once exploring */

static int capture_time_limit(void)
{
    int limit = opt_capture_max_seconds > 0 ? opt_capture_max_seconds : 180;
    if (opt_capture_timeout_set && opt_capture_timeout > 0)
    {
        if (opt_capture_timeout < limit)
            limit = opt_capture_timeout;
    }
    else
    {
        /* An active video snap may run longer than the auto-play hard cap;
         * the cap bounds reaching/capturing the fight. */
        if (opt_auto_clip_gameplay && capture_gameplay_seen)
            limit += opt_auto_clip_seconds;
        if (capture_gameplay_seen)
            limit += 5; /* finish the ~1-2 s screenshot window */
    }
    if (ex_engaged)
        limit += opt_explore_extra_seconds;
    return limit;
}

static const char *capture_state_name(int state)
{
    switch (state)
    {
    case CAP_STATE_TITLE: return "title";
    case CAP_STATE_SELECT: return "select";
    case CAP_STATE_GAMEPLAY: return "gameplay";
    case CAP_STATE_GAMEOVER: return "gameover";
    case CAP_STATE_STAGE: return "stage";
    default: return "none";
    }
}

static void capture_gameplay_failure_detail(char *out, size_t size)
{
    if (capture_have_last_ready)
    {
        snprintf(out, size,
                 "gameplay detected (%d enemies on screen, level '%s') but no usable frame was captured",
                 capture_last_ready.enemies_onscreen, capture_last_ready.level_name);
        return;
    }
    if (!capture_info_valid)
    {
        snprintf(out, size, "gameplay not detected (no engine capture info)");
        return;
    }
    if (!capture_info.level_loaded)
        snprintf(out, size, "no normal level loaded (last screen: %s)",
                 capture_state_name(capture_info.state));
    else if (capture_info.level_menu)
        snprintf(out, size, "level '%s' is a menu/title/select level (no gameplay)",
                 capture_info.level_name);
    else if (capture_info.level_intro)
        snprintf(out, size, "level '%s' is an intro/cutscene level (no gameplay)",
                 capture_info.level_name);
    else if (capture_info.level_worldmap)
        snprintf(out, size, "level '%s' is a world map/mission select level (no gameplay)",
                 capture_info.level_name);
    else if (capture_info.level_training)
        snprintf(out, size, "tutorial/training stage only: level '%s' has no real fight",
                 capture_info.level_name);
    else if (!capture_info.level_normal)
        snprintf(out, size, "level '%s' is text/cutscene type %d",
                 capture_info.level_name, capture_info.level_type);
    else if (capture_info.scene_active)
        snprintf(out, size, "scene active in level '%s' (no gameplay)",
                 capture_info.level_name);
    else if (capture_info.text_active)
        snprintf(out, size, "text/dialogue active in level '%s' (no gameplay)",
                 capture_info.level_name);
    else if (!capture_info.player_spawned)
        snprintf(out, size, "no player entity spawned in level '%s'",
                 capture_info.level_name);
    else if (!capture_info.player_controllable)
        snprintf(out, size, "player is not controllable in level '%s'",
                 capture_info.level_name);
    else if (!capture_info.hud_visible)
        snprintf(out, size, "HUD/life bar not visible in level '%s'",
                 capture_info.level_name);
    else if (!capture_info.input_response)
        snprintf(out, size, "player did not respond to input in level '%s'",
                 capture_info.level_name);
    else if (capture_info.enemies_onscreen < 1 && capture_info.enemies_inert > 0)
        snprintf(out, size, "only inert enemies (cannot move or attack) in level '%s'",
                 capture_info.level_name);
    else if (capture_info.enemies_onscreen < 1)
        snprintf(out, size, "no visible live enemy on screen in level '%s' (%d alive, %d visible)",
                 capture_info.level_name, capture_info.enemies_alive,
                 capture_info.enemies_visible);
    else
        snprintf(out, size, "real gameplay conditions were not met in level '%s'",
                 capture_info.level_name);
}

static void capture_record_failures(const char *cause)
{
    int i;
    char buf[320];
    for (i = 0; i < 6; i++)
    {
        if (!(capture_request_mask & (1u << i)) || capture_has(i))
            continue;
        if (i == CAP_STATE_GAMEPLAY)
        {
            char detail[240];
            capture_gameplay_failure_detail(detail, sizeof(detail));
            snprintf(buf, sizeof(buf), "%s: %s", cause ? cause : "failed", detail);
        }
        else if (capture_state_seen_mask & (1u << i))
        {
            snprintf(buf, sizeof(buf), "%s: %s state reached but no usable frame (fade/blank/uniform frame rejected)",
                     cause ? cause : "failed", capture_state_name(i));
        }
        else
        {
            snprintf(buf, sizeof(buf), "%s: %s state was not reached",
                     cause ? cause : "failed", capture_state_name(i));
        }
        capture_record_failure(i, buf);
    }
}

static int get_capture_argb(uint32_t **out, int *w, int *h);

static void finish_auto_capture(void)
{
    if (capture_finished)
        return;
    capture_finished = 1;
    if (!auto_clip_pending())
        memset(synthetic_buttons, 0, sizeof(synthetic_buttons));
    capture_record_failures("not captured");
    if ((capture_request_mask & (1u << CAP_STATE_GAMEPLAY)) &&
        !capture_has(CAP_STATE_GAMEPLAY))
    {
        uint32_t *argb = NULL;
        int w = 0, h = 0;
        if (get_capture_argb(&argb, &w, &h))
        {
            if (capture_save_rejected(argb, w, h))
                fb_trace("capture: saved rejected gameplay diagnostic frame (%dx%d)", w, h);
            free(argb);
        }
    }
    capture_save_all();
    if (opt_capture_exit && !auto_clip_pending())
        quit = 1;
}

static int get_capture_argb(uint32_t **out, int *w, int *h)
{
    *out = NULL;
    *w = *h = 0;
    if (opt_capture_shader && use_gl)
    {
        unsigned char *rgba = NULL;
        int rw = 0, rh = 0, i, n;
        if (!gl_video_capture_rgba(&rgba, &rw, &rh) || !rgba)
            return 0;
        n = rw * rh;
        *out = (uint32_t *)malloc((size_t)n * sizeof(uint32_t));
        if (*out)
        {
            for (i = 0; i < n; i++)
                (*out)[i] = ((uint32_t)rgba[i * 4 + 0] << 16) |
                            ((uint32_t)rgba[i * 4 + 1] << 8) |
                            rgba[i * 4 + 2];
            *w = rw;
            *h = rh;
        }
        free(rgba);
        return *out != NULL;
    }
    {
        const uint32_t *fb = fartsbor_native_frame(w, h);
        size_t n;
        if (!fb || *w <= 0 || *h <= 0)
            return 0;
        n = (size_t)(*w) * (*h);
        *out = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (!*out)
            return 0;
        memcpy(*out, fb, n * sizeof(uint32_t));
        return 1;
    }
}

static void do_manual_screenshot(void)
{
    uint32_t *argb = NULL;
    int w = 0, h = 0;
    if (get_capture_argb(&argb, &w, &h))
    {
        if (capture_save_manual(argb, w, h, fartsbor_engine_id()))
        {
            snprintf(notice_text, sizeof(notice_text), "Screenshot saved");
            notice_until = SDL_GetTicks() + 2000;
        }
        free(argb);
    }
    else
    {
        snprintf(notice_text, sizeof(notice_text), "Screenshot unavailable");
        notice_until = SDL_GetTicks() + 2000;
    }
}

static void argb_to_rgb(const uint32_t *argb, int w, int h, uint8_t *rgb)
{
    size_t i, n = (size_t)w * h;
    for (i = 0; i < n; i++)
    {
        rgb[i * 3 + 0] = (uint8_t)((argb[i] >> 16) & 0xFF);
        rgb[i * 3 + 1] = (uint8_t)((argb[i] >> 8) & 0xFF);
        rgb[i * 3 + 2] = (uint8_t)(argb[i] & 0xFF);
    }
}

static void rgba_to_rgb(const unsigned char *rgba, int w, int h, uint8_t *rgb)
{
    size_t i, n = (size_t)w * h;
    for (i = 0; i < n; i++)
    {
        rgb[i * 3 + 0] = rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }
}

static int record_start_now(void)
{
    char path[1200];
    time_t now = time(NULL);
    struct tm tmv;
    int w = 0, h = 0;

    if (video_record_active())
        return 1;
    if (opt_record_shader && use_gl)
    {
        unsigned char *rgba = NULL;
        if (!gl_video_capture_rgba(&rgba, &w, &h))
            return 0;
        free(rgba);
    }
    else
    {
        const uint32_t *fb = fartsbor_native_frame(&w, &h);
        if (!fb || w <= 0 || h <= 0)
            return 0;
    }
    if (!opt_ffmpeg[0])
        resolve_ffmpeg();
    if (!opt_ffmpeg[0] || !file_readable(opt_ffmpeg))
    {
        fprintf(stderr, "record: ffmpeg not found (use --ffmpeg <path>)\n");
        snprintf(notice_text, sizeof(notice_text), "ffmpeg not found");
        notice_until = SDL_GetTicks() + 3000;
        return 0;
    }
    {
        struct tm *tmp = localtime(&now);
        if (tmp)
            tmv = *tmp;
        else
            memset(&tmv, 0, sizeof(tmv));
    }
    snprintf(path, sizeof(path), "%s/clip-%04d%02d%02d-%02d%02d%02d.mp4",
             capture_dir(), tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    record_width = w;
    record_height = h;
    record_fps = (int)(core_fps + 0.5);
    if (record_fps <= 0)
        record_fps = 60;
    if (!video_record_start(opt_ffmpeg, path, w, h, record_fps, audio_rate, opt_capture_audio ? 2 : 0))
        return 0;
    record_started_frame = (int)engine_frames;
    snprintf(notice_text, sizeof(notice_text), "Recording started");
    notice_until = SDL_GetTicks() + 2000;
    return 1;
}

static void record_stop_now(void)
{
    if (video_record_active())
    {
        video_record_stop();
        snprintf(notice_text, sizeof(notice_text), "Recording saved");
        notice_until = SDL_GetTicks() + 2500;
    }
}

static void record_toggle(void)
{
    if (video_record_active())
        record_stop_now();
    else
        record_start_now();
}

static void record_one_frame(void)
{
    uint8_t *rgb;
    if (!video_record_active() || video_record_paused())
        return;
    if (opt_record_shader && use_gl)
    {
        unsigned char *rgba = NULL;
        int w = 0, h = 0;
        if (!gl_video_capture_rgba(&rgba, &w, &h) || !rgba)
            return;
        if (w != record_width || h != record_height)
        {
            free(rgba);
            return;
        }
        rgb = (uint8_t *)malloc((size_t)w * h * 3);
        if (rgb)
        {
            rgba_to_rgb(rgba, w, h, rgb);
            video_record_frame(rgb, w, h);
            free(rgb);
        }
        free(rgba);
    }
    else
    {
        const uint32_t *fb;
        int w = 0, h = 0;
        fb = fartsbor_native_frame(&w, &h);
        if (!fb || w != record_width || h != record_height)
            return;
        rgb = (uint8_t *)malloc((size_t)w * h * 3);
        if (rgb)
        {
            argb_to_rgb(fb, w, h, rgb);
            video_record_frame(rgb, w, h);
            free(rgb);
        }
    }
}

static int auto_explore_flip;
static int auto_explore_stuck;
static float auto_explore_last_x;
static int auto_explore_have_x;
static char auto_explore_level[128];

/* Forward in a level that scrolls toward screen-left (direction left/leftright)
 * is screen-left; the old bot only held Right and froze at the right edge.
 * When the player stops moving (level edge/map screen), sweep the other way so
 * enemies/markers behind or markers on a world-map stage are reached. */
static uint16_t auto_walk_mask(const fb_capture_info *info)
{
    int left = 0;
    uint16_t right_bit = (uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_RIGHT);
    uint16_t left_bit = (uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_LEFT);
    if (info)
    {
        if (strcmp(auto_explore_level, info->level_name) != 0)
        {
            snprintf(auto_explore_level, sizeof(auto_explore_level), "%s",
                     info->level_name);
            auto_explore_flip = 0;
            auto_explore_stuck = 0;
            auto_explore_have_x = 0;
        }
        {
            float dx = info->player_x - auto_explore_last_x;
            if (dx < 0)
                dx = -dx;
            if (!auto_explore_have_x || dx > 0.25f)
                auto_explore_stuck = 0;
            else
                auto_explore_stuck++;
        }
        auto_explore_last_x = info->player_x;
        auto_explore_have_x = 1;
        if (auto_explore_stuck >= 90)
        {
            auto_explore_flip = !auto_explore_flip;
            auto_explore_stuck = 0;
        }
        left = (info->scroll_left ? 1 : 0) ^ auto_explore_flip;
    }
    return left ? left_bit : right_bit;
}

/* ------------------------------------------------------------------------ */
/* Extended auto-play: only for runs the normal routine has not got into a
 * fight.  It takes over after a level has been tried for a while, when the
 * game sits in the pause menu, or when only a training stage is reached. */
#define EX_STALL_FRAMES (30 * 60)    /* normal level */
#define EX_STALL_SPECIAL (20 * 60)   /* intro/menu level with a player in it */
#define EX_TRAINING_FRAMES (25 * 60)
#define EX_PHASE_FRAMES (7 * 60)
#define EX_MAX_MODES 3

static int ex_level_frames, ex_pause_frames, ex_training_frames;
static int ex_mode, ex_restart_frames, ex_blocked, ex_jump;
static float ex_last_x;
static char ex_level[128];

#define EX_BIT(x) ((uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_##x))
#define EX_PULSE(period, at) ((ex_level_frames % (period)) >= (at) && \
                              (ex_level_frames % (period)) < (at) + 4)

/* Returns 1 and sets *out when the explorer replaces this frame's input. */
static int auto_explore(int state, const fb_capture_info *info, uint16_t *out)
{
    uint16_t b = 0;
    int phase, special, fwd, back;
    float dx;

    if (!info || capture_gameplay_seen)
        return 0;

    if (!info->level_loaded)
    {
        ex_restart_frames = 0;
        ex_level_frames = ex_pause_frames = 0;
        ex_level[0] = 0;
        return 0;
    }
    if (strcmp(ex_level, info->level_name) != 0)
    {
        snprintf(ex_level, sizeof(ex_level), "%s", info->level_name);
        ex_level_frames = ex_training_frames = ex_blocked = ex_jump = 0;
    }

    /* Pause menu: nothing happens until it is closed.  When leaving a training
     * stage, choose "End Game" (one step down) instead of "Continue". */
    if (info->paused)
    {
        ex_pause_frames++;
        if (ex_restart_frames)
        {
            if (ex_pause_frames >= 20 && ex_pause_frames < 24)
                b = EX_BIT(DOWN);
            if (ex_pause_frames >= 50 && ex_pause_frames < 54)
                b = EX_BIT(START);
            if (ex_pause_frames >= 90)
                ex_pause_frames = 0;
        }
        else if (ex_pause_frames > 90 && (ex_pause_frames % 60) < 4)
            b = EX_BIT(START);
        *out = b;
        return 1;
    }
    ex_pause_frames = 0;

    if (ex_restart_frames)
    {
        /* Ask for the pause menu; give up after 10 s (mods without one). */
        if (++ex_restart_frames > 10 * 60)
            ex_restart_frames = 0;
        else
        {
            *out = (ex_restart_frames % 45) < 4 ? EX_BIT(START) : 0;
            return 1;
        }
    }

    if (state == CAP_STATE_TITLE || state == CAP_STATE_SELECT ||
        state == CAP_STATE_STAGE || state == CAP_STATE_GAMEOVER)
        return 0;

    /* Only a training stage so far: start again with the next game mode. */
    if (info->level_training && !capture_fight_frames &&
        ++ex_training_frames >= EX_TRAINING_FRAMES && info->num_modes > 1 &&
        ex_mode < EX_MAX_MODES && ex_mode < info->num_modes - 1)
    {
        ex_mode++;
        ex_engaged = 1;
        gameplay_test_set_exploring();
        ex_training_frames = 0;
        ex_restart_frames = 1;
        fartsbor_set_bot_mode(ex_mode);
        fb_trace("explore: training stage '%s', restarting with game mode %d of %d",
                 info->level_name, ex_mode + 1, info->num_modes);
        return 0;
    }

    special = info->level_intro || info->level_menu || info->level_worldmap ||
              info->level_type == 2;
    ex_level_frames++;
    if (ex_level_frames < (special ? EX_STALL_SPECIAL : EX_STALL_FRAMES))
        return 0;
    if (!ex_engaged)
        fb_trace("explore: no fight in level '%s', trying other inputs", info->level_name);
    ex_engaged = 1;
    gameplay_test_set_exploring();

    if (info->text_active || info->scene_active || !info->player_spawned)
    {
        /* Dialogue, cutscene or a select screen built as a level: press the
         * buttons one at a time with pauses, sometimes moving the cursor. */
        if (EX_PULSE(120, 0))
            b |= EX_BIT(Y);
        if (EX_PULSE(120, 30))
            b |= EX_BIT(START);
        if (EX_PULSE(120, 60))
            b |= EX_BIT(B);
        if (EX_PULSE(360, 90))
            b |= EX_BIT(RIGHT);
        if (EX_PULSE(360, 210))
            b |= EX_BIT(DOWN);
        if (EX_PULSE(600, 100))
            b |= EX_BIT(A);
        *out = b;
        return 1;
    }

    fwd = info->scroll_left ? 0 : 1; /* 1 = right */
    back = !fwd;
    phase = (ex_level_frames / EX_PHASE_FRAMES) % 6;
    /* Mostly forward, so that progress is not walked back again. */
    if ((phase % 2) == 0 && info->goal_kind)
    {
        /* Walk up to the nearest enemy, or the exit/door. */
        if (info->goal_dx > 24.0f)
            b |= EX_BIT(RIGHT);
        else if (info->goal_dx < -24.0f)
            b |= EX_BIT(LEFT);
        if (info->goal_dz > 8.0f)
            b |= EX_BIT(DOWN);
        else if (info->goal_dz < -8.0f)
            b |= EX_BIT(UP);
    }
    else
    {
        int lane = (ex_level_frames / 75) % 4; /* up, straight, down, straight */
        int right = (phase == 5) ? back : fwd;
        if (phase == 2 || phase == 4)
        {
            /* Doors and paths above or below: mostly vertical, sweeping across. */
            b |= phase == 2 ? EX_BIT(UP) : EX_BIT(DOWN);
            if ((ex_level_frames % 150) < 90)
                b |= right ? EX_BIT(RIGHT) : EX_BIT(LEFT);
        }
        else
        {
            b |= right ? EX_BIT(RIGHT) : EX_BIT(LEFT);
            if (lane == 0)
                b |= EX_BIT(UP);
            else if (lane == 2)
                b |= EX_BIT(DOWN);
        }
    }

    /* Blocked while walking sideways: jump over it. */
    dx = info->player_x - ex_last_x;
    ex_last_x = info->player_x;
    if ((b & (EX_BIT(LEFT) | EX_BIT(RIGHT))) && dx < 0.25f && dx > -0.25f)
        ex_blocked++;
    else
        ex_blocked = 0;
    if (ex_blocked >= 30)
    {
        ex_blocked = 0;
        ex_jump = 6;
    }
    if (ex_jump)
    {
        ex_jump--;
        b |= EX_BIT(B);
    }
    else if (EX_PULSE(50, 0))
        b |= EX_BIT(Y); /* attack, talk, open */
    *out = b;
    return 1;
}

static void auto_present_input(int state, const fb_capture_info *info);

static void auto_synthetic_input(int state, const fb_capture_info *info)
{
    uint16_t b;
    auto_present_input(state, info);
    if (auto_explore(state, info, &b))
        synthetic_buttons[0] = b;
}

static void auto_present_input(int state, const fb_capture_info *info)
{
    uint16_t b = 0;
    int f = capture_state_frames;

    /* One tap of a few frames, repeated: the menu needs an edge, not a held button. */
    #define TAP(mask, first, period, len) \
        do { if (f >= (first) && ((f - (first)) % (period)) < (len)) b |= (mask); } while (0)

    /* World maps / mission-select stages built as levels are not gameplay, but
     * the bot still walks and attacks to reach a marker/stage entry. */
    if (info && info->level_worldmap &&
        state != CAP_STATE_TITLE && state != CAP_STATE_SELECT &&
        state != CAP_STATE_STAGE && state != CAP_STATE_GAMEOVER)
    {
        b |= auto_walk_mask(info);
        if ((f / 75) % 2 == 0)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
        else
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
        if (f > 45 && (f % 60) < 3)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
        if (f > 60 && (f % 90) < 3)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_A;
        synthetic_buttons[0] = b;
        return;
    }

    /* Text/dialogue inside a level or a scene/cutscene: skip it with attack
     * buttons (and Start for scenes) instead of counting it as gameplay. */
    if (info && (info->text_active || info->scene_active) &&
        state != CAP_STATE_TITLE && state != CAP_STATE_SELECT &&
        state != CAP_STATE_STAGE && state != CAP_STATE_GAMEOVER)
    {
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_A, 4, 22, 3);
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_B, 12, 34, 3);
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_Y, 20, 46, 3);
        if (info->scene_active)
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 10, 50, 3);
        synthetic_buttons[0] = b;
        return;
    }

    switch (state)
    {
    case CAP_STATE_NONE:
        /* While a normal level is active but no enemy is on screen yet (or the
         * normal gameplay predicate is waiting for one), walk forward and attack
         * to start the fight. Otherwise Start/Attack skip logos and intros. */
        if (info && info->in_gameplay_level)
        {
            if (info->gameplay_ready)
            {
                int fwd_left = info->scroll_left ? 1 : 0;
                if ((f / 240) % 2 == 0)
                    b |= 1u << (fwd_left ? RETRO_DEVICE_ID_JOYPAD_LEFT : RETRO_DEVICE_ID_JOYPAD_RIGHT);
                else
                    b |= 1u << (fwd_left ? RETRO_DEVICE_ID_JOYPAD_RIGHT : RETRO_DEVICE_ID_JOYPAD_LEFT);
                if (f > 20 && (f % 26) < 3)
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
                if (f > 40 && (f % 90) < 3)
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
                if (f > 90 && (f % 150) < 3)
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_A;
            }
            else
            {
                /* Walk forward while waiting for enemies; slowly sweep z to get
                 * around background platforms/obstacles, with occasional
                 * attacks so walking is not stopped by long attack animations. */
                b |= auto_walk_mask(info);
                if ((f / 75) % 2 == 0)
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
                else
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
                if (f > 60 && (f % 120) < 3)
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
                if (info->enemies_alive > 0 && f > 30 && (f % 45) < 3)
                    b |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
            }
            break;
        }
        /* Logo / intro / unknown scene: Start and Attack both skip it. */
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 20, 40, 3);
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_A, 40, 60, 3);
        break;
    case CAP_STATE_TITLE:
        /* A title shot needs the drawn background for about a second. Hold the
         * Start taps until the title candidate has been collected. */
        if ((capture_request_mask & (1u << CAP_STATE_TITLE)) &&
            !(capture_done_mask & (1u << CAP_STATE_TITLE)) && f < 150)
            break;
        /* Start is the confirm key. Do not offer the attack/special buttons
         * here: some custom title levels treat them as quit/back, and a title
         * set keeps this state until the player reaches the game menu. */
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 20, 40, 3);
        break;
    case CAP_STATE_STAGE:
        /* Hold Start/confirm until the stage/mode menu candidate is collected:
         * a short stage screen can be dismissed in a single tap. */
        if ((capture_request_mask & (1u << CAP_STATE_STAGE)) &&
            !(capture_done_mask & (1u << CAP_STATE_STAGE)) &&
            !capture_has(CAP_STATE_STAGE))
            break;
        /* Start first: in OpenBOR's title/menu Start is the confirm key. Attack and the
         * other buttons are only offered after a few seconds, because in some mods they
         * are "back"/cancel and would keep the bot circling the menu. */
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 20, 40, 3);
        if (f >= 150)
        {
            /* Some mods put locked entries first on a game-mode menu; move down
             * to an unlocked entry instead of confirming the locked one forever. */
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_DOWN, 150, 80, 3);
        }
        if (f >= 180)
        {
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_A, 190, 90, 3);
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_B, 220, 120, 3);
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_Y, 250, 150, 3);
        }
        break;
    case CAP_STATE_SELECT:
        /* The first character is the default: nudge the cursor back to the first slot,
         * then confirm with Start only. In the 4153/3711 select screens the attack
         * buttons are "back", so offering them here only cancels the character choice. */
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_LEFT, 20, 30, 2);
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_UP, 35, 30, 2);
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 60, 45, 3);
        break;
    case CAP_STATE_GAMEPLAY:
        /* Never press Start here: in OpenBOR Start pauses the game. Attack/B/Y skip
         * opening dialogue and cutscene prompts without freezing the level. Walk
         * forward and attack until an enemy is on screen and the fight starts, then
         * keep fighting while the screenshot/clip is collected. */
        if (info && !info->in_gameplay_level)
        {
            /* Level loaded but not real gameplay yet (intro/select/text level):
             * advance/skip instead of freezing or walking into a scripted scene. */
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_A, 12, 45, 3);
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_B, 24, 60, 3);
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 30, 70, 3);
            break;
        }
        if (info && !info->gameplay_ready)
        {
            /* Real level but no enemy on screen yet: walk forward (screen-left
             * on SCROLL_LEFT levels), sweep z to get around platforms/obstacles
             * and backtrack when stuck (e.g. world-map mission select), with
             * occasional attacks until the fight starts. */
            b |= auto_walk_mask(info);
            if ((f / 75) % 2 == 0)
                b |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
            else
                b |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
            if (f > 60 && (f % 120) < 3)
                b |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
            if (info->enemies_alive > 0 && f > 30 && (f % 45) < 3)
                b |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
            break;
        }
        {
            int fwd_left = (info && info->scroll_left) ? 1 : 0;
            if ((f / 240) % 2 == 0)
                b |= 1u << (fwd_left ? RETRO_DEVICE_ID_JOYPAD_LEFT : RETRO_DEVICE_ID_JOYPAD_RIGHT);
            else
                b |= 1u << (fwd_left ? RETRO_DEVICE_ID_JOYPAD_RIGHT : RETRO_DEVICE_ID_JOYPAD_LEFT);
        }
        if (f > 20 && (f % 26) < 3)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
        if (f > 40 && (f % 90) < 3)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
        if (f > 90 && (f % 150) < 3)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_A;
        break;
    case CAP_STATE_GAMEOVER:
        /* The game-over screen closes on any button; do not dismiss it until its
         * picture has been saved. */
        if ((capture_request_mask & (1u << CAP_STATE_GAMEOVER)) &&
            !(capture_done_mask & (1u << CAP_STATE_GAMEOVER)) &&
            !capture_has(CAP_STATE_GAMEOVER))
            break;
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_START, 40, 50, 3);
        TAP(1u << RETRO_DEVICE_ID_JOYPAD_A, 60, 90, 3);
        break;
    default:
        break;
    }
    #undef TAP
    synthetic_buttons[0] = b;
}

static int auto_play_enabled;

static void capture_track_info(const fb_capture_info *info)
{
    if (!info)
    {
        capture_info_valid = 0;
        return;
    }
    capture_info = *info;
    capture_info_valid = 1;
    if (!capture_track_base_set)
    {
        capture_track_base_tick = SDL_GetTicks();
        capture_track_base_set = 1;
    }
    if (info->state >= 0 && info->state < 6)
        capture_state_seen_mask |= 1u << info->state;
    if (info->level_name[0] &&
        strcmp(info->level_name, capture_tracked_level) != 0)
    {
        snprintf(capture_tracked_level, sizeof(capture_tracked_level), "%s",
                 info->level_name);
        capture_fight_frames = 0;
    }
    if (info->level_training && info->level_loaded)
    {
        capture_tutorial_seen = 1;
        capture_training_level_seen = 1;
    }
    if (info->gameplay_ready)
    {
        if (capture_fight_frames == 0)
        {
            capture_fight_start_tick = SDL_GetTicks();
            fb_trace("capture: fight started in level '%s' (%d visible enemies on screen)",
                     info->level_name, info->enemies_onscreen);
        }
        capture_fight_frames++;
        capture_gameplay_frames++;
        capture_last_ready = *info;
        capture_have_last_ready = 1;
        /* Require a continuous one-second fight before calling it real gameplay
         * (filters menu/transition timer enemies that die immediately, such as
         * the world-map delay helper in GI JOE). */
        if (!capture_gameplay_seen && capture_fight_frames >= 60)
        {
            capture_gameplay_seen = 1;
            if (capture_first_fight_ms < 0)
                capture_first_fight_ms = (int)(capture_fight_start_tick - capture_track_base_tick);
            fb_trace("capture: real fight detected: level='%s' enemies_onscreen=%d enemies_alive=%d visible=%d entities=%d time_to_first_fight_ms=%d",
                     info->level_name, info->enemies_onscreen,
                     info->enemies_alive, info->enemies_visible,
                     info->entities, capture_first_fight_ms);
        }
    }
    else
    {
        capture_fight_frames = 0;
    }
    capture_set_gameplay_stats(capture_first_fight_ms, capture_tutorial_seen,
                               capture_training_level_seen && !capture_gameplay_seen);
}

static void state_watch_tick(int state, const fb_capture_info *info)
{
    if (state != capture_state)
    {
        fb_trace("capture: state %d -> %d (entities=%d, frame=%ld)",
                 capture_state, state, capture_info.entities, engine_frames);
        if (capture_state == CAP_STATE_GAMEPLAY &&
            capture_has(CAP_STATE_GAMEPLAY) && capture_gameplay_frames >= 60)
            capture_done_mask |= 1u << CAP_STATE_GAMEPLAY;
        else if (capture_state != CAP_STATE_NONE &&
                 capture_state != CAP_STATE_GAMEPLAY &&
                 capture_has(capture_state))
            capture_done_mask |= 1u << capture_state;
        capture_state = state;
        capture_state_frames = 0;
        if (state == CAP_STATE_GAMEPLAY)
            capture_gameplay_frames = 0;
    }
    capture_state_frames++;
    capture_total_frames++;
    if (state >= 0 && state < 6)
        capture_state_seen_mask |= 1u << state;
    /* A mod without any loading log line still gets input after two minutes;
     * every normal mod sets the flag from its model/menu log line. */
    if (!engine_input_ready && engine_frames > 120 * 60)
        engine_input_ready = 1;
    if (engine_input_ready && !engine_input_was_ready)
    {
        engine_input_was_ready = 1;
        capture_state_frames = 0;
        gameplay_test_engine_ready();
    }
    if (auto_play_enabled && engine_input_ready)
        auto_synthetic_input(state, info);
    else
        memset(synthetic_buttons, 0, sizeof(synthetic_buttons));
    }

static void auto_capture_tick(int state, int entities, const fb_capture_info *info)
{
    uint32_t *argb = NULL;
    int w = 0, h = 0;
    int want;
    int limit;

    if (!capture_request_mask || capture_finished)
        return;
    if (state < 0 || state >= 32)
        return;
    if (capture_force_gameover_sent &&
        !(capture_done_mask & (1u << CAP_STATE_GAMEOVER)))
        capture_force_gameover_frames++;
    want = (capture_request_mask & (1u << state)) != 0;

    /* Non-gameplay states keep the original stable-frame candidate schedule. */
    if (want && state != CAP_STATE_GAMEPLAY &&
        capture_state_frames >= 20 && capture_state_frames % 12 == 0 &&
        !(capture_done_mask & (1u << state)))
    {
        if (get_capture_argb(&argb, &w, &h))
        {
            if (capture_consider(state, argb, w, h, (int)engine_frames, entities))
                fb_trace("capture: candidate state %d %dx%d entities=%d", state, w, h, entities);
            free(argb);
        }
        else if (capture_state_frames < 40)
            fb_trace("capture: no frame for state %d", state);
    }

    /* Real gameplay: only offer frames once the level is normal, a controllable
     * player + HUD are present and an enemy is alive on screen. The shot is
     * taken ~1-2 s after the fight starts (best stable frame in that window). */
    if ((capture_request_mask & (1u << CAP_STATE_GAMEPLAY)) &&
        !(capture_done_mask & (1u << CAP_STATE_GAMEPLAY)) &&
        info && info->gameplay_ready &&
        capture_fight_frames >= 60 && capture_fight_frames <= 300 &&
        capture_fight_frames % 10 == 0)
    {
        if (get_capture_argb(&argb, &w, &h))
        {
            if (capture_consider_meta(CAP_STATE_GAMEPLAY, argb, w, h,
                                      (int)engine_frames, info->entities,
                                      info->enemies_onscreen, info->level_name))
                fb_trace("capture: gameplay candidate at fight frame %d (%d enemies on screen, level '%s')",
                         capture_fight_frames, info->enemies_onscreen,
                         info->level_name);
            free(argb);
        }
    }
    if ((capture_request_mask & (1u << CAP_STATE_GAMEPLAY)) &&
        !(capture_done_mask & (1u << CAP_STATE_GAMEPLAY)) &&
        info && info->gameplay_ready &&
        capture_fight_frames >= 120 && capture_has(CAP_STATE_GAMEPLAY))
    {
        capture_done_mask |= 1u << CAP_STATE_GAMEPLAY;
        fb_trace("capture: gameplay accepted after %d fight frames: %d enemies on screen, level '%s'",
                 capture_fight_frames,
                 capture_have_last_ready ? capture_last_ready.enemies_onscreen : info->enemies_onscreen,
                 capture_have_last_ready ? capture_last_ready.level_name : info->level_name);
    }

    /* --capture-force-gameover: once the gameplay candidate has been collected
     * (or the configured gameplay capture time elapsed), end the level as a
     * game over so the gameover capture can run without waiting for the bot to
     * die. Wait for a video snap to finish first (stop before game over). */
    if (opt_capture_force_gameover && !capture_force_gameover_sent &&
        (capture_request_mask & (1u << CAP_STATE_GAMEOVER)) &&
        state == CAP_STATE_GAMEPLAY && info && info->in_gameplay_level &&
        (((capture_request_mask & (1u << CAP_STATE_GAMEPLAY)) &&
          (capture_done_mask & (1u << CAP_STATE_GAMEPLAY))) ||
         (!(capture_request_mask & (1u << CAP_STATE_GAMEPLAY)) &&
          capture_gameplay_frames >= opt_capture_play_seconds * 60)) &&
        !auto_clip_pending())
    {
        capture_force_gameover_sent = 1;
        capture_force_gameover_frames = 0;
        capture_state_frames = 0;
        capture_reset_stability(CAP_STATE_GAMEOVER);
        fartsbor_force_gameover();
        fb_trace("capture: forcing gameover after %d gameplay frames (candidate=%d)",
                 capture_gameplay_frames, capture_has(CAP_STATE_GAMEPLAY));
    }

    if ((state == CAP_STATE_STAGE || state == CAP_STATE_GAMEOVER) &&
        capture_has(state))
        /* Short stage menus and the game-over screen can disappear on the next
         * button press: the first collected candidate is the picture to keep. */
        capture_done_mask |= 1u << state;
    else if (state != CAP_STATE_GAMEPLAY && state != CAP_STATE_NONE &&
             capture_state_frames >= 180 && capture_has(state))
        capture_done_mask |= 1u << state;

    if ((capture_done_mask & capture_request_mask) == capture_request_mask)
    {
        finish_auto_capture();
        return;
    }
    if ((capture_request_mask & (1u << CAP_STATE_GAMEOVER)) &&
        !auto_clip_pending() &&
        (capture_done_mask & (capture_request_mask & ~(1u << CAP_STATE_GAMEOVER))) ==
            (capture_request_mask & ~(1u << CAP_STATE_GAMEOVER)) &&
        ((capture_gameplay_frames >= opt_capture_play_seconds * 60 &&
          capture_state_frames > opt_capture_gameover_timeout * 60) ||
         (capture_force_gameover_sent &&
          capture_force_gameover_frames > opt_capture_gameover_timeout * 60)))
    {
        char cause[128];
        snprintf(cause, sizeof(cause), "gameover did not occur within %d s",
                 opt_capture_gameover_timeout);
        fprintf(stderr, "capture: gameover did not occur within %d s, saving available states\n",
                opt_capture_gameover_timeout);
        capture_record_failures(cause);
        finish_auto_capture();
        return;
    }
    limit = capture_time_limit();
    if (capture_total_frames > limit * 60)
    {
        char cause[96];
        fprintf(stderr, "capture: timeout after %d s, saving available states\n", limit);
        snprintf(cause, sizeof(cause), "timeout after %d s", limit);
        if (auto_clip_pending())
        {
            if (video_record_active())
                record_stop_now();
            auto_clip_started = 0;
            auto_clip_done = 1;
            fprintf(stderr, "record: auto-clip stopped at capture timeout\n");
        }
        capture_record_failures(cause);
        finish_auto_capture();
    }
}

static void auto_clip_finished_exit(void)
{
    if (!opt_capture_exit)
        return;
    if (!capture_request_mask || capture_finished)
        quit = 1;
}

static void auto_clip_guard_gameover(int state, const fb_capture_info *info)
{
    int gameover;
    if (!video_record_active() || !auto_clip_started || auto_clip_done)
        return;
    gameover = (state == CAP_STATE_GAMEOVER) ||
               (info && info->state == FB_STATE_GAMEOVER);
    if (!gameover)
        return;
    /* Stop before any game-over frame is written. */
    record_stop_now();
    auto_clip_started = 0;
    auto_clip_done = 1;
    fprintf(stderr, "record: auto-clip stopped before game over\n");
    auto_clip_finished_exit();
}

static void auto_clip_tick(int state, const fb_capture_info *info)
{
    if (opt_auto_clip_seconds <= 0 || auto_clip_done)
        return;
    if (!video_record_active())
    {
        int trigger;
        if (opt_auto_clip_gameplay)
            trigger = info && info->gameplay_ready && capture_gameplay_seen;
        else
            trigger = (state == CAP_STATE_TITLE && engine_frames > 2 * 60);
        if (trigger && record_start_now())
        {
            auto_clip_started = 1;
            auto_clip_frames = 0;
            if (opt_auto_clip_gameplay && info)
                fprintf(stderr, "record: auto-clip started in gameplay (%d enemies on screen, level '%s')\n",
                        info->enemies_onscreen, info->level_name);
            else
                fprintf(stderr, "record: auto-clip started\n");
        }
    }
    else if (auto_clip_started)
    {
        auto_clip_frames++;
        if (auto_clip_frames >= opt_auto_clip_seconds * record_fps)
        {
            record_stop_now();
            auto_clip_started = 0;
            auto_clip_done = 1;
            fprintf(stderr, "record: auto-clip finished after %d s\n", opt_auto_clip_seconds);
            auto_clip_finished_exit();
        }
    }
}

static void fill_capture_info_fallback(int state, int entities,
                                       fb_capture_info *info)
{
    memset(info, 0, sizeof(*info));
    info->state = state;
    info->entities = entities;
    info->level_loaded = (state == CAP_STATE_GAMEPLAY);
    info->level_type = 0;
    info->level_normal = (state == CAP_STATE_GAMEPLAY);
    info->level_playable = (state == CAP_STATE_GAMEPLAY);
    info->level_menu = 0;
    info->level_intro = 0;
    info->level_worldmap = 0;
    info->level_training = 0;
    info->level_entry_type = 0;
    info->player_spawned = (state == CAP_STATE_GAMEPLAY && entities > 0);
    info->player_controllable = info->player_spawned;
    info->hud_visible = info->level_normal && info->player_spawned;
    info->input_active = 0;
    info->input_response = info->player_spawned; /* no detailed hook available */
    info->in_gameplay_level = info->level_normal && info->player_spawned &&
                              info->player_controllable && info->hud_visible;
    info->enemies_alive = entities > 1 ? entities - 1 : 0;
    info->enemies_visible = info->enemies_alive;
    info->enemies_onscreen = info->enemies_alive;
    info->real_fight = info->in_gameplay_level && info->enemies_onscreen >= 1;
    info->gameplay_ready = info->real_fight;
    snprintf(info->level_name, sizeof(info->level_name), "%s",
             state == CAP_STATE_GAMEPLAY ? "capture-level" : "");
}

static void auto_play_timeout_tick(void)
{
    int limit;
    if (capture_request_mask && !capture_finished)
        return; /* handled by auto_capture_tick */
    if (opt_auto_clip_seconds <= 0 || auto_clip_done)
        return;
    limit = capture_time_limit();
    if (capture_total_frames <= limit * 60)
        return;
    fprintf(stderr, "record: auto-clip timeout after %d s (gameplay %s), stopping\n",
            limit, capture_gameplay_seen ? "detected" : "not detected");
    if (video_record_active())
        record_stop_now();
    auto_clip_started = 0;
    auto_clip_done = 1;
    if (opt_capture_exit)
        quit = 1;
}

static void capture_auto_start_tick(void)
{
    unsigned pre_mask;
    int wants_play;
    if (capture_auto_start_on == 2)
        return;
    if (opt_auto_start)
    {
        capture_auto_start_on = 2;
        return;
    }
    if (capture_auto_start_on == 1)
    {
        /* The navigation helper is only for getting through menus/custom menu
         * levels; turn it off once the fight is reached so the engine does not
         * auto-dismiss a game-over or ending screen before it is captured. */
        if (capture_gameplay_seen)
        {
            fartsbor_set_auto_start(0);
            capture_auto_start_on = 2;
            fb_trace("capture: disabling engine auto-start after real gameplay started");
        }
        return;
    }
    wants_play = (capture_request_mask &
                  ((1u << CAP_STATE_GAMEPLAY) | (1u << CAP_STATE_GAMEOVER))) != 0 ||
                 (opt_auto_clip_seconds > 0 && opt_auto_clip_gameplay);
    if (!wants_play)
        return;
    pre_mask = (1u << CAP_STATE_TITLE) | (1u << CAP_STATE_SELECT) |
               (1u << CAP_STATE_STAGE);
    if ((capture_request_mask & pre_mask & ~capture_done_mask) != 0)
        return;
    capture_auto_start_on = 1;
    fartsbor_set_auto_start(1);
    fb_trace("capture: enabling engine auto-start navigation (mask=0x%x done=0x%x)",
             capture_request_mask, capture_done_mask);
}

static void process_engine_frame(void)
{
    int entities = 0;
    int state;
    const uint32_t *fb;
    int fw = 0, fh = 0;
    fb_capture_info info;

    engine_frames++;
    state = fartsbor_engine_state(&entities);
    if (!fartsbor_capture_info(&info))
        fill_capture_info_fallback(state, entities, &info);
    capture_track_info(&info);
    if ((capture_request_mask || auto_play_enabled) && engine_frames % 60 == 0)
        fb_trace("capture: frame=%ld state=%d entities=%d ready=%d enemies=%d/%d visible=%d level='%s' scene=%d text=%d player=%d/%d hud=%d input=%d/%d playable=%d menu=%d intro=%d map=%d training=%d real=%d px=%.0f pz=%.0f",
                 engine_frames, state, entities, info.gameplay_ready,
                 info.enemies_onscreen, info.enemies_alive, info.enemies_visible,
                 info.level_name, info.scene_active, info.text_active,
                 info.player_spawned, info.player_controllable, info.hud_visible,
                 info.input_active, info.input_response, info.level_playable,
                 info.level_menu, info.level_intro, info.level_worldmap,
                 info.level_training, info.real_fight, info.player_x, info.player_z);
    state_watch_tick(state, &info);
    capture_auto_start_tick();
    fb = fartsbor_native_frame(&fw, &fh);
    gameplay_test_frame(state, entities, fb, fw, fh, &info);
    if (gameplay_test_should_quit())
        quit = 1;
    if (gameplay_test_active() && !fartsbor_engine_loaded())
        gameplay_test_engine_exit(fartsbor_engine_exit_status());
    if (video_record_active() && !video_record_paused())
    {
        auto_clip_guard_gameover(state, &info);
        if (video_record_active() && !video_record_paused())
            record_one_frame();
    }
    if (capture_request_mask && !capture_finished)
        auto_capture_tick(state, entities, &info);
    if (opt_auto_clip_seconds > 0)
    {
        auto_play_timeout_tick();
        auto_clip_tick(state, &info);
    }
}

static void update_menu_activate(void)
{
    if (!ROMSETBOR_SELF_UPDATE)
        return;
    if (update_menu_selected == 0)
    {
        if (su_is_studio_launch())
            return;
        memset(&update_menu_check, 0, sizeof(update_menu_check));
        if (!su_check_update(su_installed_version(), &update_menu_check))
        {
            snprintf(update_menu_message, sizeof(update_menu_message), "%s",
                     update_menu_check.error[0] ? update_menu_check.error : "Update check failed");
            update_menu_page = UM_PAGE_ERROR;
            fb_trace("self-update: check failed: %s", update_menu_message);
        }
        else
        {
            update_menu_check_valid = 1;
            update_menu_yes = 0;
            update_menu_page = update_menu_check.update_available ? UM_PAGE_CONFIRM : UM_PAGE_INFO;
            fb_trace("self-update: check installed='%s' latest='%s' update=%d notes_len=%u",
                     update_menu_check.installed, update_menu_check.latest,
                     update_menu_check.update_available,
                     (unsigned)strlen(update_menu_check.release.notes));
        }
    }
    else if (update_menu_selected == 1)
    {
        opt_check_updates_at_startup = !opt_check_updates_at_startup;
        if (!su_save_config_option(opt_config, "check_updates_at_startup",
                                   opt_check_updates_at_startup))
        {
            snprintf(notice_text, sizeof(notice_text), "Config save failed");
            notice_until = SDL_GetTicks() + 3000;
            fb_trace("self-update: could not save check_updates_at_startup to '%s'", opt_config);
        }
        else
        {
            snprintf(notice_text, sizeof(notice_text), "Check at startup: %s",
                     opt_check_updates_at_startup ? "ON" : "OFF");
            notice_until = SDL_GetTicks() + 2000;
            fb_trace("self-update: check_updates_at_startup=%s saved to '%s'",
                     opt_check_updates_at_startup ? "on" : "off", opt_config);
        }
    }
    else if (update_menu_selected == 2)
    {
        char backup[256];
        su_latest_backup_name(update_exe_dir, backup, sizeof(backup));
        if (!backup[0])
        {
            snprintf(update_menu_message, sizeof(update_menu_message),
                     "No update backup found under backups\\updates");
            update_menu_page = UM_PAGE_ERROR;
        }
        else
        {
            snprintf(update_menu_message, sizeof(update_menu_message),
                     "Restore backup %s?", backup);
            update_menu_yes = 0;
            update_menu_page = UM_PAGE_ROLLBACK_CONFIRM;
        }
    }
}

static void update_menu_confirm_yes(void)
{
    char err[512] = "";
    if (update_menu_page == UM_PAGE_CONFIRM)
    {
        if (!update_menu_check_valid)
            return;
        if (!su_install_update(&update_menu_check, update_exe_dir, 1, g_argc, g_argv,
                               err, sizeof(err)))
        {
            snprintf(update_menu_message, sizeof(update_menu_message), "%s",
                     err[0] ? err : "Update failed");
            update_menu_page = UM_PAGE_ERROR;
            fb_trace("self-update: install failed: %s", update_menu_message);
        }
        else
        {
            snprintf(notice_text, sizeof(notice_text), "Update staged - restarting...");
            notice_until = SDL_GetTicks() + 5000;
            fb_trace("self-update: update staged; exiting for helper swap");
            quit = 1;
        }
    }
    else if (update_menu_page == UM_PAGE_ROLLBACK_CONFIRM)
    {
        if (!su_rollback_update(update_exe_dir, 1, g_argc, g_argv, err, sizeof(err)))
        {
            snprintf(update_menu_message, sizeof(update_menu_message), "%s",
                     err[0] ? err : "Rollback failed");
            update_menu_page = UM_PAGE_ERROR;
            fb_trace("self-update: rollback failed: %s", update_menu_message);
        }
        else
        {
            snprintf(notice_text, sizeof(notice_text), "Rollback staged - restarting...");
            notice_until = SDL_GetTicks() + 5000;
            fb_trace("self-update: rollback staged; exiting for helper restore");
            quit = 1;
        }
    }
    refresh_rollback_backup();
}

static int env_flag(const char *name);
static void state_notice(const char *text, unsigned ms);

/* ---------------------------------------- the "save states question" ---- */


/* What this run did because of the question, for after the load. */
static struct
{
    int used;               /* the save-state engine was tried */
    int store;              /* write `after` when it has loaded */
    int after;
    int declined;           /* "no": remember the engine that really loads */
    int recalled;           /* an earlier "yes" or "no" chose the engine */
    char after_engine[SC_ENGINE_MAX];
    int old_saves;          /* there were saves with the other engine */
    char key[SC_KEY_MAX];
    char engine[32], alternative[32];
} sq;

static void save_choice_file(char *out, size_t size)
{
    snprintf(out, size, "%s/%s", save_dir, SC_FILE_NAME);
}

/* Runs that nobody watches or that must behave the same every time. */
static int save_question_automation(void)
{
    return opt_netplay || env_flag("ROMSETBOR_NETPLAY") ||
           opt_attract || env_flag("ROMSETBOR_ATTRACT") ||
           opt_replay || env_flag("ROMSETBOR_REPLAY") ||
           capture_request_mask || opt_auto_capture[0] || opt_capture_exit ||
           opt_capture_force_gameover || opt_auto_clip_seconds > 0 || opt_auto_clip_gameplay ||
           opt_gameplay_test[0] || opt_gameplay_exit || opt_macro_test ||
           getenv("ROMSETBOR_STATE_TEST") || getenv("ROMSETBOR_FF_TEST");
}

/* Capture and gameplay-test runs keep their promise of no Saves writes next
 * to the game: --saves-with-game stays inactive there (normal Saves only). */
static int saves_with_game_disabled_for_mode(void)
{
    return capture_request_mask || opt_auto_capture[0] ||
           opt_capture_exit || opt_capture_force_gameover ||
           opt_auto_clip_seconds > 0 || opt_auto_clip_gameplay ||
           opt_gameplay_test[0] || opt_gameplay_exit || opt_macro_test;
}

/* The key of this game in the choices file; 0 when nothing may be asked or
 * remembered in this run. */
static int save_question_key(const char *pak_path, const char *content_path, char *key, size_t size)
{
    if (save_question_automation() || !save_prompt_possible(window))
    {
        fb_trace("save question: not asked (automation or no visible window)");
        return 0;
    }
    return sc_key(pak_path, content_path, key, size);
}

/* Called by the core before it chooses: an earlier answer is the user's choice
 * of engine. */
static int save_question_remembered(const char *pak_path, const char *content_path,
                                    char *engine_name, size_t size)
{
    char file[1200];
    int stored;

    memset(&sq, 0, sizeof(sq));
    if (!save_question_key(pak_path, content_path, sq.key, sizeof(sq.key)))
        return 0;
    save_choice_file(file, sizeof(file));
    stored = sc_store_get(file, sq.key, engine_name, size);
    if (stored != SC_YES && !(stored == SC_NO && opt_save_question != SC_ALWAYS))
        return 0;
    sq.recalled = 1;            /* if it stops loading, mark it as failed */
    snprintf(sq.alternative, sizeof(sq.alternative), "%s", engine_name);
    return 1;
}

/* Called by the core while loading (fb_host.h). 1: use the save-state engine,
 * 0: keep the chosen one, -1: stop loading. */
static int save_question_answer(const fb_save_question *q)
{
    char file[1200], old_engine[SC_ENGINE_MAX];
    int stored, answer;

    memset(&sq, 0, sizeof(sq));
    if (!save_question_key(q->pak_path, q->content_path, sq.key, sizeof(sq.key)))
        return 0;
    save_choice_file(file, sizeof(file));
    stored = sc_store_get(file, sq.key, old_engine, sizeof(old_engine));
    snprintf(sq.engine, sizeof(sq.engine), "%s", q->engine);
    snprintf(sq.alternative, sizeof(sq.alternative), "%s", q->alternative);
    sq.old_saves = q->saves_engine && !q->saves_alternative;

    if (stored == SC_FAILED || stored == SC_PENDING)
    {
        /* it did not load last time, or took the program down with it */
        if (stored == SC_PENDING)
            sc_store_put(file, sq.key, SC_FAILED, old_engine);
        return 0;
    }
    /* a remembered engine that is still in this build was used before asking;
     * a "yes" for one that is gone still means save states */
    if (stored == SC_YES || opt_save_question == SC_ALWAYS)
    {
        sq.used = sq.store = 1;
        if (stored == SC_NO)    /* "Always prefer" does not erase a "no" */
        {
            sq.after = SC_NO;
            snprintf(sq.after_engine, sizeof(sq.after_engine), "%s", old_engine);
        }
        else
        {
            sq.after = SC_YES;
            snprintf(sq.after_engine, sizeof(sq.after_engine), "%s", q->alternative);
        }
        sc_store_put(file, sq.key, SC_PENDING, q->alternative);
        return 1;
    }
    if (stored == SC_NO || opt_save_question == SC_NEVER)
        return 0;

    answer = save_prompt_run(window, renderer, use_gl, q);
    if (answer == SAVE_PROMPT_YES)
    {
        sq.used = sq.store = 1;
        sq.after = SC_YES;
        snprintf(sq.after_engine, sizeof(sq.after_engine), "%s", q->alternative);
        sc_store_put(file, sq.key, SC_PENDING, q->alternative);
        return 1;
    }
    if (answer == SAVE_PROMPT_NO)
    {
        sq.declined = 1;
        sc_store_put(file, sq.key, SC_NO, q->engine);
    }
    if (answer == SAVE_PROMPT_QUIT)
    {
        quit = 1;
        return -1;
    }
    return 0;
}

/* Records how the save-state engine did; loaded = the engine now running. */
static void save_question_loaded(const char *loaded)
{
    char file[1200];

    if (!sq.used && !sq.declined && !(sq.recalled && fartsbor_remembered_engine_failed()))
        return;
    save_choice_file(file, sizeof(file));
    if (sq.recalled)
    {
        sc_store_put(file, sq.key, SC_FAILED, sq.alternative);
        return;
    }
    if (sq.declined)
    {
        /* the chosen engine may not have loaded the game: pin the one that did */
        if (loaded)
            sc_store_put(file, sq.key, SC_NO, loaded);
        return;
    }
    if (!loaded || strcmp(loaded, sq.alternative))
    {
        fb_trace("save question: engine %s could not load the game", sq.alternative);
        sc_store_put(file, sq.key, SC_FAILED, sq.alternative);
        return;
    }
    if (sq.store)
        sc_store_put(file, sq.key, sq.after, sq.after_engine);
    if (sq.old_saves)
        snprintf(notice_text, sizeof(notice_text), "Using %s. Older saves stay with engine %s.",
                 sq.alternative, sq.engine);
    else
        snprintf(notice_text, sizeof(notice_text), "Using %s. Saves are kept per engine.",
                 sq.alternative);
    fprintf(stderr, "[RomsetBOR] %s\n", notice_text);
    notice_until = SDL_GetTicks() + 5000;
}

static const char *save_question_label(void)
{
    return opt_save_question == SC_ALWAYS ? "Always prefer" :
           (opt_save_question == SC_NEVER ? "Never ask" : "Ask");
}

static void save_question_cycle(int dir)
{
    char msg[80];
    opt_save_question = (opt_save_question + 3 + dir) % 3;
    if (sc_config_set(opt_config, "save_state_question", sc_mode_name(opt_save_question)))
        snprintf(msg, sizeof(msg), "Applies from the next game start");
    else
        snprintf(msg, sizeof(msg), "Setting could not be saved");
    state_notice(msg, 2000);
}

/* ------------------------------------------------------- save states ---- */

static void state_notice(const char *text, unsigned ms)
{
    snprintf(notice_text, sizeof(notice_text), "%s", text ? text : "");
    notice_until = SDL_GetTicks() + ms;
}

static void state_save_now(void)
{
    char err[FB_STATE_MAX_ERR] = "";
    char msg[200];
    if (!fb_state_supported())
    {
        snprintf(err, sizeof(err), "Save states are not supported for engine %s",
                 fartsbor_engine_id());
    }
    if (!fb_state_supported() || !fb_state_save_slot(state_slot, err, sizeof(err)))
    {
        snprintf(msg, sizeof(msg), "Save state %d failed: %s", state_slot,
                 err[0] ? err : "unavailable");
        fprintf(stderr, "[RomsetBOR] %s\n", msg);
        fb_trace("[RomsetBOR] %s", msg);
        state_notice(msg, 4000);
        return;
    }
    snprintf(msg, sizeof(msg), "Saved state %d (engine %s)", state_slot, fartsbor_engine_id());
    fprintf(stderr, "[RomsetBOR] %s\n", msg);
    fb_trace("[RomsetBOR] %s", msg);
    state_notice(msg, 2500);
}

static void state_load_now(void)
{
    char err[FB_STATE_MAX_ERR] = "";
    char msg[220];
    if (!fb_state_supported())
    {
        snprintf(err, sizeof(err), "Save states are not supported for engine %s",
                 fartsbor_engine_id());
    }
    if (!fb_state_supported() || !fb_state_load_slot(state_slot, err, sizeof(err)))
    {
        snprintf(msg, sizeof(msg), "Load state %d refused: %s", state_slot,
                 err[0] ? err : "unavailable");
        fprintf(stderr, "[RomsetBOR] %s\n", msg);
        fb_trace("[RomsetBOR] %s", msg);
        state_notice(msg, 5000);
        return;
    }
    snprintf(msg, sizeof(msg), "Loaded state %d (engine %s)", state_slot, fartsbor_engine_id());
    fprintf(stderr, "[RomsetBOR] %s\n", msg);
    fb_trace("[RomsetBOR] %s", msg);
    state_notice(msg, 2500);
}

static void rewind_unavailable_notice(void)
{
    char msg[120];
    snprintf(msg, sizeof(msg), "Rewind is not available: engine %s has no save states",
             fartsbor_engine_id());
    fprintf(stderr, "[RomsetBOR] %s\n", msg);
    fb_trace("[RomsetBOR] %s", msg);
    state_notice(msg, 4000);
}

static void state_cycle_slot(int delta)
{
    char msg[64];
    state_slot = (state_slot - 1 + delta + FB_STATE_SLOTS) % FB_STATE_SLOTS + 1;
    snprintf(msg, sizeof(msg), "Save state slot %d", state_slot);
    state_notice(msg, 1500);
    fb_trace("[RomsetBOR] %s", msg);
}

static void state_hash_log(const char *tag)
{
    const uint32_t *fb;
    int w = 0, h = 0;
    uint64_t hash = 1469598103934665603ULL;
    int entities = 0;
    int st;
    long i, n;
    fb = fartsbor_native_frame(&w, &h);
    if (fb && w > 0 && h > 0)
    {
        n = (long)w * h;
        for (i = 0; i < n; i++)
        {
            uint32_t p = fb[i];
            hash ^= (unsigned char)(p & 0xFF); hash *= 1099511628211ULL;
            hash ^= (unsigned char)((p >> 8) & 0xFF); hash *= 1099511628211ULL;
            hash ^= (unsigned char)((p >> 16) & 0xFF); hash *= 1099511628211ULL;
            hash ^= (unsigned char)((p >> 24) & 0xFF); hash *= 1099511628211ULL;
        }
    }
    st = fartsbor_engine_state(&entities);
    fprintf(stderr, "ROMBOR_STATE_HASH %s w=%d h=%d hash=%016llx state=%d entities=%d stage=%s slot=%d\n",
            tag ? tag : "-", w, h, (unsigned long long)hash, st, entities,
            fartsbor_engine_stage(), state_slot);
    fb_trace("ROMBOR_STATE_HASH %s w=%d h=%d hash=%016llx state=%d entities=%d stage=%s slot=%d",
             tag ? tag : "-", w, h, (unsigned long long)hash, st, entities,
             fartsbor_engine_stage(), state_slot);
}

static void host_action(int function);
static int f1_menu_key(SDL_Keycode sym);

static void state_test_parse(void)
{
    const char *env = getenv("ROMSETBOR_STATE_TEST");
    char buf[16384];
    char *tok, *save = NULL;
    if (!env || !env[0])
        return;
    snprintf(buf, sizeof(buf), "%s", env);
    for (tok = strtok_r(buf, ";,", &save); tok && state_test_count < 1024;
         tok = strtok_r(NULL, ";,", &save))
    {
        char *p1, *p2;
        state_test_step *s = &state_test_steps[state_test_count];
        memset(s, 0, sizeof(*s));
        p1 = strchr(tok, ':');
        if (!p1) continue;
        *p1++ = 0;
        s->frame = atol(tok);
        p2 = strchr(p1, ':');
        if (p2) { *p2++ = 0; s->arg = atoi(p2); }
        snprintf(s->op, sizeof(s->op), "%s", p1);
        state_test_count++;
    }
    if (state_test_count)
        fprintf(stderr, "[RomsetBOR] state test script: %d step(s)\n", state_test_count);
}

static void state_test_run(long frame)
{
    int i;
    for (i = 0; i < state_test_count; i++)
    {
        state_test_step *s = &state_test_steps[i];
        if (s->done || frame < s->frame)
            continue;
        s->done = 1;
        if (!strcmp(s->op, "save"))
        {
            if (s->arg) state_slot = s->arg;
            state_save_now();
        }
        else if (!strcmp(s->op, "load"))
        {
            if (s->arg) state_slot = s->arg;
            state_load_now();
        }
        else if (!strcmp(s->op, "slot"))
        {
            if (s->arg >= 1 && s->arg <= FB_STATE_SLOTS)
                state_slot = s->arg;
        }
        else if (!strcmp(s->op, "hash"))
        {
            char tag[64];
            snprintf(tag, sizeof(tag), "frame%ld", frame);
            state_hash_log(tag);
        }
        else if (!strcmp(s->op, "shot"))
        {
            do_manual_screenshot();
            fb_trace("state test: screenshot at frame %ld", frame);
        }
        else if (!strcmp(s->op, "menu"))
        {
            host_action(HK_MENU);
        }
        else if (!strcmp(s->op, "left"))
        {
            if (overlay_moves) f1_menu_key(SDLK_LEFT);
        }
        else if (!strcmp(s->op, "right"))
        {
            if (overlay_moves) f1_menu_key(SDLK_RIGHT);
        }
        else if (!strcmp(s->op, "up"))
        {
            if (overlay_moves) f1_menu_key(SDLK_UP);
        }
        else if (!strcmp(s->op, "down"))
        {
            if (overlay_moves) f1_menu_key(SDLK_DOWN);
        }
        else if (!strcmp(s->op, "enter"))
        {
            if (overlay_moves) f1_menu_key(SDLK_RETURN);
        }
        else if (!strcmp(s->op, "tab_next"))
        {
            if (overlay_moves) f1_menu_key(SDLK_e);
        }
        else if (!strcmp(s->op, "tab_prev"))
        {
            if (overlay_moves) f1_menu_key(SDLK_q);
        }
        else if (!strcmp(s->op, "btn"))
        {
            state_test_buttons[0] = (uint16_t)s->arg;
        }
        else if (!strcmp(s->op, "btn1"))
        {
            state_test_buttons[1] = (uint16_t)s->arg;
        }
        else if (!strcmp(s->op, "weapon"))
        {
            int token = 0;
            if (s->arg == 0)
            {
                token = 0;
            }
            else
            {
                int slot = 0;
                char name[96] = "";
                if (fartsbor_weapon_info(0, s->arg - 1, &slot, name, (int)sizeof(name)))
                    token = slot;
                else
                    token = -1;
            }
            if (token >= 0)
                fartsbor_weapon_select(0, token);
        }
        else if (!strcmp(s->op, "list_weapons"))
        {
            int n = fartsbor_weapon_count(0);
            int k;
            fb_trace("state test: weapon list count=%d", n);
            for (k = 0; k < n; k++)
            {
                int slot = 0;
                char name[96] = "";
                if (fartsbor_weapon_info(0, k, &slot, name, (int)sizeof(name)))
                    fb_trace("state test: weapon[%d] token=%d name=%s", k, slot, name);
            }
        }
        else if (!strcmp(s->op, "rewind_on"))
        {
            opt_rewind = 1;
            fb_state_rewind_set_enabled(1);
        }
        else if (!strcmp(s->op, "rewind_off"))
        {
            opt_rewind = 1;
            state_test_rewind_hold = 0;
            fb_state_rewind_set_enabled(0);
        }
        else if (!strcmp(s->op, "rewind_hold_on"))
        {
            opt_rewind = 1;
            fb_state_rewind_set_enabled(1);
            state_test_rewind_hold = 1;
        }
        else if (!strcmp(s->op, "rewind_hold_off"))
            state_test_rewind_hold = 0;
        else if (!strcmp(s->op, "quit"))
            quit = 1;
    }
}

static int ff_speed_cycle(int cur, int dir)
{
    if (cur <= 2)
        return dir > 0 ? 4 : 8;
    if (cur <= 4)
        return dir > 0 ? 8 : 2;
    return dir > 0 ? 2 : 4;
}

static void ff_log_event(const char *event, const char *reason)
{
    const char *rs = reason ? reason : "";
    fprintf(stderr,
            "ROMBOR_FASTFORWARD_JSON {\"event\":\"%s\",\"speed\":%d,\"toggle\":%d,"
            "\"engine_frames\":%ld,\"host_frame\":%ld,\"ms\":%lu,\"reason\":\"%s\"}\n",
            event ? event : "", opt_ff_speed, opt_ff_toggle, engine_frames,
            g_host_frame, (unsigned long)SDL_GetTicks(), rs);
    fb_trace("fast-forward event: %s speed=%dx toggle=%d engine_frames=%ld host_frame=%ld ms=%lu reason=%s",
             event ? event : "", opt_ff_speed, opt_ff_toggle, engine_frames,
             g_host_frame, (unsigned long)SDL_GetTicks(), rs[0] ? rs : "-");
}

static int env_flag(const char *name)
{
    const char *v = getenv(name);
    if (!v || !v[0])
        return 0;
    return strcmp(v, "0") != 0 && strcmp(v, "off") != 0 &&
           strcmp(v, "false") != 0;
}

/* Fast-forward is off in non-interactive/automated modes unless the user
 * explicitly asks for it (--fast-forward-allow-automation / config). */
static const char *fast_forward_block_reason(void)
{
    if (opt_ff_allow_automation)
        return NULL;
    if (opt_netplay || env_flag("ROMSETBOR_NETPLAY"))
        return "netplay";
    if (opt_attract || env_flag("ROMSETBOR_ATTRACT"))
        return "attract";
    if (opt_replay || env_flag("ROMSETBOR_REPLAY"))
        return "replay";
    if (gameplay_test_active())
        return "gameplay-test";
    if (capture_request_mask && !capture_finished)
        return "capture";
    if (auto_play_enabled)
        return "automation";
    if (opt_auto_clip_seconds > 0 && !auto_clip_done)
        return "attract/auto-clip";
    if (video_record_active())
        return "recording";
    if (fartsbor_replay_active())
        return "engine-replay";
    return NULL;
}

static void ff_test_parse(void)
{
    const char *env = getenv("ROMSETBOR_FF_TEST");
    char buf[2048];
    char *tok, *save = NULL;
    if (!env || !env[0])
        return;
    snprintf(buf, sizeof(buf), "%s", env);
    for (tok = strtok_r(buf, ";,", &save); tok && ff_test_count < FF_TEST_MAX_STEPS;
         tok = strtok_r(NULL, ";,", &save))
    {
        char *p1, *p2;
        ff_test_step *s = &ff_test_steps[ff_test_count];
        memset(s, 0, sizeof(*s));
        p1 = strchr(tok, ':');
        if (!p1)
            continue;
        *p1++ = 0;
        s->frame = atol(tok);
        p2 = strchr(p1, ':');
        if (p2)
        {
            *p2++ = 0;
            s->arg = atoi(p2);
        }
        snprintf(s->op, sizeof(s->op), "%s", p1);
        ff_test_count++;
    }
    if (ff_test_count)
        fprintf(stderr, "[RomsetBOR] fast-forward test script: %d step(s)\n",
                ff_test_count);
}

static void ff_test_run(long frame)
{
    int i;
    for (i = 0; i < ff_test_count; i++)
    {
        ff_test_step *s = &ff_test_steps[i];
        if (s->done || frame < s->frame)
            continue;
        s->done = 1;
        if (!strcmp(s->op, "hold_on"))
            ff_test_hold = 1;
        else if (!strcmp(s->op, "hold_off"))
            ff_test_hold = 0;
        else if (!strcmp(s->op, "speed"))
        {
            opt_ff_speed = s->arg <= 2 ? 2 : (s->arg <= 4 ? 4 : 8);
            ff_log_event("speed", "test");
        }
        else if (!strcmp(s->op, "mark"))
            ff_log_event("mark", "test");
        else if (!strcmp(s->op, "quit"))
            quit = 1;
    }
}

/* ---------------------------------------------- F1 menu: tabs and rows */

static void host_action(int function);
static void f1_shader_step(int dir);
static void f1_param_step(int k, int dir);
static void f1_set_tab(int tab);

enum { F1_TAB_GAME, F1_TAB_CHEATS, F1_TAB_MOVES, F1_TAB_CONTROLS, F1_TAB_SYSTEM, F1_TAB_COUNT };

static const char *const f1_tab_names[F1_TAB_COUNT] = { "Game", "Cheats", "Moves", "Controls", "System" };

/* Items of the Game and System tabs (row order is set by f1_row_item()). */
enum
{
    F1_ITEM_SAVE, F1_ITEM_LOAD, F1_ITEM_SLOT, F1_ITEM_REWIND, F1_ITEM_FF, F1_ITEM_RESUME,
    F1_ITEM_SAVE_QUESTION, F1_ITEM_SAVE_RESET, F1_ITEM_UPDATES, F1_ITEM_UPDATE_STARTUP,
    F1_ITEM_ROLLBACK, F1_ITEM_QUIT, F1_ITEM_SHADERS, F1_ITEM_SHADER_ON, F1_ITEM_SHADER_PICK,
    F1_ITEM_MENU_COLOR, F1_ITEM_PARAM = 100 /* shader parameters: F1_ITEM_PARAM + index */
};

/* Cheats tab: a table-driven list. To add a live toggle set its FB_CHEAT_*
 * bit; restart rows carry a CLI flag; the Give weapon row cycles the current
 * character's usable weapons list and applies the chosen one to player 1. */
enum { CHEAT_ROW_TOGGLE, CHEAT_ROW_RESTART, CHEAT_ROW_WEAPON };
typedef struct
{
    const char *label;
    unsigned bit;               /* FB_CHEAT_* for a live toggle, 0 otherwise */
    const char *restart_flag;   /* "--start-as" / "--unlock-secrets" for a restart row */
    int kind;                   /* CHEAT_ROW_* */
} cheat_row_t;

static const cheat_row_t cheat_rows[] = {
    { "Infinite lives", FB_CHEAT_LIVES, NULL, CHEAT_ROW_TOGGLE },
    { "Infinite credits", FB_CHEAT_CREDITS, NULL, CHEAT_ROW_TOGGLE },
    { "Infinite health", FB_CHEAT_HEALTH, NULL, CHEAT_ROW_TOGGLE },
    { "One-hit kills", FB_CHEAT_ONEHIT, NULL, CHEAT_ROW_TOGGLE },
    { "Infinite ammo", FB_CHEAT_AMMO, NULL, CHEAT_ROW_TOGGLE },
    { "Infinite special gauge", FB_CHEAT_SPECIAL, NULL, CHEAT_ROW_TOGGLE },
    { "Give weapon", 0, NULL, CHEAT_ROW_WEAPON },
    { "Enemies can't see you", FB_CHEAT_STEALTH, NULL, CHEAT_ROW_TOGGLE },
    { "Invincible", FB_CHEAT_INVINCIBLE, NULL, CHEAT_ROW_TOGGLE },
    { "Character not drawn", FB_CHEAT_HIDDEN, NULL, CHEAT_ROW_TOGGLE },
    { "Start as character (next start)", 0, "--start-as", CHEAT_ROW_RESTART },
    { "Unlock secrets (next start)", 0, "--unlock-secrets", CHEAT_ROW_RESTART },
};

/* Runtime cheats need an engine built with OB_FEATURE_RUNTIME_CHEATS. The host
 * has no accessor for the engine's feature bits yet, so until one exists
 * (define FB_HAVE_ENGINE_FEATURES once fartsbor_engine_features() is declared)
 * the live toggles read "not available". */
static int cheats_supported(void)
{
#ifdef FB_HAVE_ENGINE_FEATURES
    return fartsbor_engine_loaded() &&
           (fartsbor_engine_features() & OB_FEATURE_RUNTIME_CHEATS) != 0;
#else
    return 0;
#endif
}

/* Value of --start-as for the next start, "" for the select screen (Random). */
static char cheat_start_as[64];

/* Start-as picker: Random plus the game's playable models from the same
 * source as --list-characters (data/models.txt through ob_list_characters). */
#define START_CHAR_MAX 512
#define START_CHAR_LEN 64
typedef struct
{
    char label[START_CHAR_LEN];  /* shown in the menu (ASCII copy is fitted) */
    char value[START_CHAR_LEN];  /* passed to --start-as, "" for Random */
} start_char_t;

static start_char_t start_char_list[START_CHAR_MAX];
static int start_char_count;
static int start_char_loaded;
static int cheat_start_pick;

/* Restart confirm: shown when a cheat needs the game to start again. */
static int relaunch_confirm;     /* 1 while the dialog is open */
static int relaunch_yes;         /* 0 No (default), 1 Yes */
static int relaunch_row;         /* cheat row that asked */
static int relaunch_turn_on;     /* the new state of that row */

static int f1_ci_equal(const char *a, const char *b)
{
    if (!a || !b)
        return a == b;
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

static int f1_hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int f1_json_string(const char **pp, char *out, size_t cap)
{
    const char *p = *pp;
    size_t u = 0;

    if (!out || cap == 0)
        return 0;
    out[0] = 0;
    if (*p != '"')
        return 0;
    p++;
    while (*p && *p != '"')
    {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\')
        {
            char e;
            if (!*p)
                break;      /* trailing backslash: stop at the end of the input */
            e = *p++;
            if (e == '"') c = '"';
            else if (e == '\\') c = '\\';
            else if (e == '/') c = '/';
            else if (e == 'b') c = '\b';
            else if (e == 'f') c = '\f';
            else if (e == 'n') c = '\n';
            else if (e == 'r') c = '\r';
            else if (e == 't') c = '\t';
            else if (e == 'u')
            {
                unsigned int cp = 0;
                int k, h;
                for (k = 0; k < 4 && p[k]; k++)
                {
                    h = f1_hexval((unsigned char)p[k]);
                    if (h < 0)
                        break;
                    cp = cp * 16u + (unsigned int)h;
                }
                p += k;
                if (k == 4 && cp >= 0xD800 && cp <= 0xDBFF &&
                    p[0] == '\\' && p[1] == 'u')
                {
                    unsigned int lo = 0;
                    int ok = 1;
                    for (k = 0; k < 4; k++)
                    {
                        h = f1_hexval((unsigned char)p[2 + k]);
                        if (h < 0) { ok = 0; break; }
                        lo = lo * 16u + (unsigned int)h;
                    }
                    if (ok && lo >= 0xDC00 && lo <= 0xDFFF)
                    {
                        cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
                        p += 6;
                    }
                }
                if (cp < 0x80u)
                {
                    if (u + 1 < cap) out[u++] = (char)cp;
                }
                else if (cp < 0x800u)
                {
                    if (u + 2 < cap)
                    {
                        out[u++] = (char)(0xC0u | (cp >> 6));
                        out[u++] = (char)(0x80u | (cp & 0x3Fu));
                    }
                }
                else if (cp < 0x10000u)
                {
                    if (u + 3 < cap)
                    {
                        out[u++] = (char)(0xE0u | (cp >> 12));
                        out[u++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                        out[u++] = (char)(0x80u | (cp & 0x3Fu));
                    }
                }
                else
                {
                    if (u + 4 < cap)
                    {
                        out[u++] = (char)(0xF0u | (cp >> 18));
                        out[u++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
                        out[u++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                        out[u++] = (char)(0x80u | (cp & 0x3Fu));
                    }
                }
                continue;
            }
            else
                c = (unsigned char)e;
        }
        if (u + 1 < cap)
            out[u++] = (char)c;
    }
    out[u] = 0;
    if (*p == '"')
        p++;
    *pp = p;
    return 1;
}

/* Reads the JSON from --list-characters (same ob_list_characters call) and
 * fills the picker: entry 0 is Random, then each player model's name. */
static void start_chars_load(void)
{
    char path[2048], root[1200];
    fb_content_result content;
    FILE *tf;
    char *buf = NULL;
    size_t len = 0;
    const char *want;
    int i;

    if (start_char_loaded)
        return;
    start_char_loaded = 1;
    start_char_count = 0;
    snprintf(start_char_list[0].label, START_CHAR_LEN, "Random");
    start_char_list[0].value[0] = 0;
    start_char_count = 1;
    cheat_start_pick = 0;

    if (!game_arg_path[0])
        return;
    snprintf(path, sizeof(path), "%s", game_arg_path);
    if (save_dir[0])
    {
        snprintf(root, sizeof(root), "%s/OpenBOR/", save_dir);
        if (fb_content_resolve(game_arg_path, root, &content) &&
            content.path[0])
            snprintf(path, sizeof(path), "%s", content.path);
    }
    tf = tmpfile();
    if (tf)
    {
        if (ob_list_characters(path, tf) == 0)
        {
            long sz;
            fseek(tf, 0, SEEK_END);
            sz = ftell(tf);
            fseek(tf, 0, SEEK_SET);
            if (sz > 0 && sz < 8 * 1024 * 1024)
            {
                buf = (char *)malloc((size_t)sz + 1);
                if (buf)
                {
                    len = fread(buf, 1, (size_t)sz, tf);
                    buf[len] = 0;
                }
            }
        }
        fclose(tf);
    }
    if (buf)
    {
        const char *p = strstr(buf, "\"characters\"");
        if (p)
            p = strchr(p, '[');
        if (p)
        {
            p++;
            while (*p && start_char_count < START_CHAR_MAX)
            {
                char name[START_CHAR_LEN] = "";
                while (*p && isspace((unsigned char)*p))
                    p++;
                if (*p == ',') { p++; continue; }
                if (*p == ']')
                    break;
                if (*p != '{') { p++; continue; }
                p++;
                while (*p && *p != '}')
                {
                    while (*p && (isspace((unsigned char)*p) || *p == ','))
                        p++;
                    if (*p == '}' || !*p)
                        break;
                    if (*p == '"')
                    {
                        char key[64], val[START_CHAR_LEN];
                        if (!f1_json_string(&p, key, sizeof(key)))
                            break;
                        while (*p && isspace((unsigned char)*p))
                            p++;
                        if (*p == ':')
                            p++;
                        while (*p && isspace((unsigned char)*p))
                            p++;
                        if (*p == '"')
                        {
                            if (f1_json_string(&p, val, sizeof(val)) &&
                                !strcmp(key, "name") && !name[0])
                                snprintf(name, sizeof(name), "%s", val);
                        }
                        else
                        {
                            while (*p && *p != ',' && *p != '}')
                                p++;
                        }
                    }
                    else
                        p++;
                }
                if (*p == '}')
                    p++;
                if (name[0])
                {
                    snprintf(start_char_list[start_char_count].label,
                             START_CHAR_LEN, "%s", name);
                    snprintf(start_char_list[start_char_count].value,
                             START_CHAR_LEN, "%s", name);
                    start_char_count++;
                }
            }
        }
        free(buf);
    }
    want = cheat_start_as[0] ? cheat_start_as : opt_start_as;
    if (want && want[0])
    {
        for (i = 1; i < start_char_count; i++)
        {
            if (f1_ci_equal(start_char_list[i].value, want))
            {
                cheat_start_pick = i;
                snprintf(cheat_start_as, sizeof(cheat_start_as), "%s",
                         start_char_list[i].value);
                break;
            }
        }
    }
}

static void cheat_start_step(int dir)
{
    int n;

    if (!start_char_loaded)
        start_chars_load();
    n = start_char_count > 0 ? start_char_count : 1;
    cheat_start_pick = (cheat_start_pick + (dir >= 0 ? 1 : -1) + n) % n;
    if (cheat_start_pick <= 0 || cheat_start_pick >= start_char_count)
    {
        cheat_start_pick = 0;
        cheat_start_as[0] = 0;
    }
    else
        snprintf(cheat_start_as, sizeof(cheat_start_as), "%s",
                 start_char_list[cheat_start_pick].value);
}

#define GIVE_WEAPON_MAX 256
typedef struct
{
    int slot;
    char name[96];
} give_weapon_entry_t;

static give_weapon_entry_t gw_entries[GIVE_WEAPON_MAX];
static give_weapon_entry_t gw_fetched[GIVE_WEAPON_MAX];
static int gw_count;
static int gw_pick;             /* 0 = None, 1..gw_count = entry + 1 */
static int gw_last_engine_sel;

static int weapons_supported(void)
{
#ifdef FB_HAVE_ENGINE_FEATURES
    return fartsbor_engine_loaded() &&
           (fartsbor_engine_features() & OB_FEATURE_WEAPON_CHEAT) != 0;
#else
    return 0;
#endif
}

/* Reads the current character's usable weapons list into gw_fetched. */
static int give_weapon_fetch(void)
{
    int total, i, n = 0;

    if (!weapons_supported())
        return 0;
    total = fartsbor_weapon_count(0);
    if (total < 0)
        total = 0;
    if (total > GIVE_WEAPON_MAX)
        total = GIVE_WEAPON_MAX;
    for (i = 0; i < total; i++)
    {
        int slot = 0;
        char name[96] = "";
        if (!fartsbor_weapon_info(0, i, &slot, name, (int)sizeof(name)))
            continue;
        if (slot <= 0 || !name[0])
            continue;
        gw_fetched[n].slot = slot;
        snprintf(gw_fetched[n].name, sizeof(gw_fetched[n].name), "%s", name);
        n++;
    }
    return n;
}

static int give_weapon_find_slot(int slot)
{
    int i;
    if (slot <= 0)
        return 0;
    for (i = 0; i < gw_count; i++)
        if (gw_entries[i].slot == slot)
            return i + 1;
    return 0;
}

/* Refreshes the weapon list and reconciles the menu choice with character
 * changes and with selections reset/applied by the engine. */
static void give_weapon_sync(void)
{
    int n = give_weapon_fetch();
    int changed = n != gw_count;
    int i, engsel;

    if (!changed)
    {
        for (i = 0; i < n; i++)
        {
            if (gw_entries[i].slot != gw_fetched[i].slot ||
                strcmp(gw_entries[i].name, gw_fetched[i].name) != 0)
            {
                changed = 1;
                break;
            }
        }
    }
    if (changed)
    {
        gw_count = n;
        for (i = 0; i < n; i++)
            gw_entries[i] = gw_fetched[i];
        {
            char list[1400];
            size_t used = 0;
            list[0] = 0;
            for (i = 0; i < n; i++)
            {
                if (used + strlen(gw_entries[i].name) + 4 < sizeof(list))
                    used += (size_t)snprintf(list + used, sizeof(list) - used,
                                             "%s%s", i ? ", " : "", gw_entries[i].name);
            }
            fb_trace("give weapon list (%d): %s", n, n ? list : "(none)");
        }
    }
    engsel = weapons_supported() ? fartsbor_weapon_selected(0) : 0;
    if (changed)
    {
        gw_last_engine_sel = engsel;
        gw_pick = give_weapon_find_slot(engsel);
    }
    else if (engsel != gw_last_engine_sel)
    {
        gw_last_engine_sel = engsel;
        gw_pick = give_weapon_find_slot(engsel);
    }
    if (gw_pick < 0 || gw_pick > gw_count)
        gw_pick = 0;
}

static void give_weapon_step(int dir)
{
    int n;
    give_weapon_sync();
    n = gw_count + 1;
    if (n <= 1)
        return;
    gw_pick = (gw_pick + (dir >= 0 ? 1 : -1) + n) % n;
}

static void give_weapon_apply(void)
{
    int slot = 0;
    const char *name = "None";
    char msg[160];

    if (!weapons_supported())
    {
        state_notice("Give weapon is not available for this engine", 2500);
        return;
    }
    give_weapon_sync();
    if (gw_count == 0)
    {
        state_notice("No usable weapons for this character", 2500);
        fb_trace("give weapon: no usable weapons for player 1");
        return;
    }
    if (gw_pick > 0 && gw_pick <= gw_count)
    {
        slot = gw_entries[gw_pick - 1].slot;
        name = gw_entries[gw_pick - 1].name;
    }
    if (!fartsbor_weapon_select(0, slot))
    {
        state_notice("Could not give weapon to player 1", 2500);
        return;
    }
    fb_trace("give weapon apply: token=%d name=%s", fartsbor_weapon_selected(0), name);
    gw_last_engine_sel = fartsbor_weapon_selected(0);
    snprintf(msg, sizeof(msg), "Weapon: %s", name);
    state_notice(msg, 2000);
}

static int cheat_count(void)
{
    return (int)(sizeof(cheat_rows) / sizeof(cheat_rows[0]));
}

/* Value text of cheat row i. Live toggles read the engine's state. */
static void cheat_value(int i, char *out, size_t out_size)
{
    const cheat_row_t *r = &cheat_rows[i];

    if (r->kind == CHEAT_ROW_WEAPON)
    {
        if (!weapons_supported())
        {
            snprintf(out, out_size, "not available");
            return;
        }
        give_weapon_sync();
        if (gw_count == 0)
            snprintf(out, out_size, "No usable weapons");
        else if (gw_pick > 0 && gw_pick <= gw_count)
            snprintf(out, out_size, "%s", gw_entries[gw_pick - 1].name);
        else
            snprintf(out, out_size, "None");
        return;
    }
    if (r->kind == CHEAT_ROW_RESTART || r->restart_flag)
    {
        if (r->restart_flag && !strcmp(r->restart_flag, "--start-as"))
            snprintf(out, out_size, "%s", cheat_start_as[0] ? cheat_start_as : "Random");
        else
            snprintf(out, out_size, "%s", opt_unlock_secrets ? "On" : "Off");
        return;
    }
    if (!cheats_supported())
        snprintf(out, out_size, "not available");
    else
        snprintf(out, out_size, "%s", fartsbor_get_cheat(r->bit) ? "On" : "Off");
}

/* Opens the restart confirm for a row that needs a relaunch. */
static void cheat_open_confirm(int i, int turn_on)
{
    relaunch_row = i;
    relaunch_turn_on = turn_on;
    relaunch_yes = 0;
    relaunch_confirm = 1;
}

/* Left/Right on cheat row i. Start-as cycles Random + loaded characters;
 * Give weapon cycles None + current character's weapons; the other rows
 * behave like Enter (toggle / ask to restart). */
static void cheat_adjust(int i, int dir)
{
    const cheat_row_t *r = &cheat_rows[i];

    if (r->kind == CHEAT_ROW_WEAPON)
    {
        give_weapon_step(dir);
        return;
    }
    if (r->restart_flag && !strcmp(r->restart_flag, "--start-as"))
    {
        cheat_start_step(dir);
        return;
    }
    if (r->restart_flag)
    {
        cheat_open_confirm(i, !opt_unlock_secrets);
        return;
    }
    if (!cheats_supported())
    {
        state_notice("Not available: this engine has no runtime cheats", 2500);
        return;
    }
    fartsbor_set_cheat(r->bit, !fartsbor_get_cheat(r->bit));
}

/* Enter/A on cheat row i. Live toggles flip at once; restart rows ask first;
 * Give weapon applies the chosen weapon to player 1. */
static void cheat_activate(int i)
{
    const cheat_row_t *r = &cheat_rows[i];

    if (r->kind == CHEAT_ROW_WEAPON)
    {
        give_weapon_apply();
        return;
    }
    if (r->restart_flag)
    {
        if (!strcmp(r->restart_flag, "--start-as"))
        {
            /* Always relaunch: Random removes --start-as from the child. */
            cheat_open_confirm(i, 1);
            return;
        }
        cheat_open_confirm(i, !opt_unlock_secrets);
        return;
    }
    if (!cheats_supported())
    {
        state_notice("Not available: this engine has no runtime cheats", 2500);
        return;
    }
    fartsbor_set_cheat(r->bit, !fartsbor_get_cheat(r->bit));
}

/* Windows: relaunch the same command line with the cheat options replaced.
 * strip: option names removed (--start-as also drops its value); add: options
 * appended. Arguments are quoted for CreateProcess, non-ASCII paths included. */
#ifdef _WIN32
typedef struct { wchar_t *s; size_t n, cap; } relaunch_buf;

static int rb_put(relaunch_buf *b, wchar_t c)
{
    if (b->n + 2 > b->cap)
    {
        size_t nc = b->cap ? b->cap * 2 : 512;
        wchar_t *nw = (wchar_t *)realloc(b->s, nc * sizeof(wchar_t));
        if (!nw)
            return 0;
        b->s = nw;
        b->cap = nc;
    }
    b->s[b->n++] = c;
    b->s[b->n] = 0;
    return 1;
}

/* One argument, quoted the way the MS C runtime parses it back. */
static int rb_arg(relaunch_buf *b, const wchar_t *a)
{
    int quote = !*a || wcspbrk(a, L" \t\"") != NULL;
    if (!quote)
    {
        for (; *a; a++)
            if (!rb_put(b, *a))
                return 0;
        return 1;
    }
    if (!rb_put(b, L'"'))
        return 0;
    for (;;)
    {
        size_t bs = 0, k;
        while (*a == L'\\')
        {
            bs++;
            a++;
        }
        if (*a == L'\0')
        {
            for (k = 0; k < bs * 2; k++)
                if (!rb_put(b, L'\\'))
                    return 0;
            break;
        }
        if (*a == L'"')
        {
            for (k = 0; k < bs * 2 + 1; k++)
                if (!rb_put(b, L'\\'))
                    return 0;
            if (!rb_put(b, L'"'))
                return 0;
        }
        else
        {
            for (k = 0; k < bs; k++)
                if (!rb_put(b, L'\\'))
                    return 0;
            if (!rb_put(b, *a))
                return 0;
        }
        a++;
    }
    return rb_put(b, L'"');
}

static int relaunch_wide(const char *utf8, wchar_t *out, size_t cap)
{
    return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, (int)cap) > 0;
}
#endif

static int relaunch_game(const char *const *strip, int nstrip, const char *const *add, int nadd,
                         const char *env_name, const char *env_value, char *err, size_t errsz)
{
#ifdef _WIN32
    LPWSTR *wargv = NULL;
    int wargc = 0, i, ok = 0;
    relaunch_buf b = { NULL, 0, 0 };
    wchar_t exe[1024];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;

    wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv || wargc < 1 || !GetModuleFileNameW(NULL, exe, 1024))
    {
        snprintf(err, errsz, "could not read the command line");
        LocalFree(wargv);
        return 0;
    }
    if (!rb_arg(&b, exe))
        goto out_of_memory;
    for (i = 1; i < wargc; i++)
    {
        int skip = 0, s;
        for (s = 0; s < nstrip && !skip; s++)
        {
            wchar_t w[64];
            size_t wl;
            if (!relaunch_wide(strip[s], w, sizeof(w) / sizeof(w[0])))
                continue;
            wl = wcslen(w);
            if (!_wcsicmp(wargv[i], w))
            {
                skip = 1;
                if (!_wcsicmp(w, L"--start-as") && i + 1 < wargc)
                    i++;                 /* drop the value too */
            }
            else if (!_wcsnicmp(wargv[i], w, wl) && wargv[i][wl] == L'=')
                skip = 1;
        }
        if (!skip && !rb_put(&b, L' ') )
            goto out_of_memory;
        if (!skip && !rb_arg(&b, wargv[i]))
            goto out_of_memory;
    }
    for (i = 0; i < nadd; i++)
    {
        wchar_t w[512];
        if (!relaunch_wide(add[i], w, sizeof(w) / sizeof(w[0])))
            continue;
        if (!rb_put(&b, L' ') || !rb_arg(&b, w))
            goto out_of_memory;
    }
    /* the child inherits ROMSET_STUDIO_LAUNCH and the rest of the environment */
    /* the child gets exactly this value (NULL removes it) */
    SetEnvironmentVariableA(env_name, env_value);

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(NULL, b.s, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        ok = 1;
    }
    else
        snprintf(err, errsz, "could not start the game again (error %lu)",
                 (unsigned long)GetLastError());
    LocalFree(wargv);
    free(b.s);
    return ok;
out_of_memory:
    snprintf(err, errsz, "out of memory");
    LocalFree(wargv);
    free(b.s);
    return 0;
#else
    (void)strip; (void)nstrip; (void)add; (void)nadd; (void)env_name; (void)env_value;
    snprintf(err, errsz, "restart needs the Windows build");
    return 0;
#endif
}

/* Runs the restart for the open dialog. Returns 1 when the game is leaving.
 * The child keeps the cheats enabled now: CLI flags for the classic toggles,
 * ROMSETBOR_RUNTIME_CHEATS for stealth, invincible and hidden. */
static int relaunch_confirmed(void)
{
    const cheat_row_t *r = &cheat_rows[relaunch_row];
    const char *strip[12];
    const char *add[12];
    int ns = 0, na = 0, k;
    unsigned mask = cheats_supported() ? (unsigned)fartsbor_get_cheats() : 0;
    struct { unsigned bit; int on; const char *flag; } classic[6] = {
        { FB_CHEAT_LIVES, opt_cheat_lives, "--cheat-lives" },
        { FB_CHEAT_CREDITS, opt_cheat_credits, "--cheat-credits" },
        { FB_CHEAT_HEALTH, opt_cheat_health, "--cheat-health" },
        { FB_CHEAT_ONEHIT, opt_cheat_onehit, "--cheat-onehit" },
        { FB_CHEAT_AMMO, opt_cheat_ammo, "--cheat-ammo" },
        { FB_CHEAT_SPECIAL, opt_cheat_special, "--cheat-special" },
    };
    struct { unsigned bit; const char *name; } named[3] = {
        { FB_CHEAT_STEALTH, "stealth" },
        { FB_CHEAT_INVINCIBLE, "invincible" },
        { FB_CHEAT_HIDDEN, "hidden" },
    };
    static char env_value[64];
    char err[256] = "";

    if (!r->restart_flag)
        return 0;
    strip[ns++] = r->restart_flag;
    strip[ns++] = !strcmp(r->restart_flag, "--start-as") ? "--no-start-as"
                                                         : "--no-unlock-secrets";
    for (k = 0; k < 6; k++)
    {
        strip[ns++] = classic[k].flag;
        if ((mask & classic[k].bit) || classic[k].on)
            add[na++] = classic[k].flag;
    }
    if (!strcmp(r->restart_flag, "--start-as"))
    {
        /* start-as always relaunches; Random also overrides romsetbor.ini */
        if (cheat_start_as[0])
        {
            add[na++] = r->restart_flag;
            add[na++] = cheat_start_as;
        }
        else
            add[na++] = "--no-start-as";
    }
    else
    {
        add[na++] = relaunch_turn_on ? r->restart_flag : "--no-unlock-secrets";
    }
    env_value[0] = 0;
    for (k = 0; k < 3; k++)
        if (mask & named[k].bit)
        {
            snprintf(env_value + strlen(env_value), sizeof(env_value) - strlen(env_value),
                     "%s%s", env_value[0] ? "," : "", named[k].name);
        }
    if (!relaunch_game(strip, ns, add, na, "ROMSETBOR_RUNTIME_CHEATS",
                       env_value[0] ? env_value : NULL, err, sizeof(err)))
    {
        char msg[300];
        snprintf(msg, sizeof(msg), "Restart failed: %s", err);
        state_notice(msg, 4000);
        return 0;
    }
    if (opt_quick_exit)
        fartsbor_force_quick_exit();
    quit = 1;
    return 1;
}

static int f1_tab;               /* F1_TAB_* of the open menu */
static int f1_shader_page;       /* System tab: 1 while the Shaders sub-page is open */

static int f1_updates_shown(void)
{
    return ROMSETBOR_SELF_UPDATE && !su_is_studio_launch();
}

static int f1_row_count(void)
{
    switch (f1_tab)
    {
    case F1_TAB_GAME: return 6;
    case F1_TAB_CHEATS: return cheat_count();
    case F1_TAB_SYSTEM:
        if (f1_shader_page)
            return 2 + (use_gl ? gl_video_param_count() : 0);
        return f1_updates_shown() ? 8 : 5;
    default: return 0;
    }
}

/* The item on row i of the current tab (-1 on the other tabs). */
static int f1_row_item(int i)
{
    static const int game[] = {
        F1_ITEM_SAVE, F1_ITEM_LOAD, F1_ITEM_SLOT, F1_ITEM_REWIND, F1_ITEM_FF, F1_ITEM_RESUME
    };
    static const int system_all[] = {
        F1_ITEM_SAVE_QUESTION, F1_ITEM_SAVE_RESET, F1_ITEM_SHADERS, F1_ITEM_MENU_COLOR,
        F1_ITEM_UPDATES, F1_ITEM_UPDATE_STARTUP, F1_ITEM_ROLLBACK, F1_ITEM_QUIT
    };
    static const int system_plain[] = {
        F1_ITEM_SAVE_QUESTION, F1_ITEM_SAVE_RESET, F1_ITEM_SHADERS, F1_ITEM_MENU_COLOR,
        F1_ITEM_QUIT
    };

    if (f1_tab == F1_TAB_GAME)
        return game[i];
    if (f1_tab == F1_TAB_SYSTEM)
    {
        if (f1_shader_page)
            return i == 0 ? F1_ITEM_SHADER_ON : i == 1 ? F1_ITEM_SHADER_PICK : F1_ITEM_PARAM + (i - 2);
        return f1_updates_shown() ? system_all[i] : system_plain[i];
    }
    return -1;
}

static void f1_item_text(int item, char *label, size_t label_size, char *value, size_t value_size)
{
    value[0] = 0;
    switch (item)
    {
    case F1_ITEM_SAVE:
        snprintf(label, label_size, "Save state (F5)");
        snprintf(value, value_size, "slot %d", state_slot);
        break;
    case F1_ITEM_LOAD:
        snprintf(label, label_size, "Load state (F7)");
        snprintf(value, value_size, "slot %d", state_slot);
        break;
    case F1_ITEM_SLOT:
        snprintf(label, label_size, "State slot (F6)");
        snprintf(value, value_size, "%d", state_slot);
        break;
    case F1_ITEM_REWIND:
        snprintf(label, label_size, "Rewind");
        snprintf(value, value_size, "%s", opt_rewind ? "On" : "Off");
        break;
    case F1_ITEM_FF:
        snprintf(label, label_size, "Fast-forward speed");
        snprintf(value, value_size, "%dx", opt_ff_speed);
        break;
    case F1_ITEM_RESUME:
        snprintf(label, label_size, "Resume game");
        break;
    case F1_ITEM_SAVE_QUESTION:
        snprintf(label, label_size, "Save-state question");
        snprintf(value, value_size, "%s", save_question_label());
        break;
    case F1_ITEM_SAVE_RESET:
        snprintf(label, label_size, "Reset save-state choices");
        break;
    case F1_ITEM_UPDATES:
        snprintf(label, label_size, "Check for updates");
        break;
    case F1_ITEM_UPDATE_STARTUP:
        snprintf(label, label_size, "Check at startup");
        snprintf(value, value_size, "%s", opt_check_updates_at_startup ? "On" : "Off");
        break;
    case F1_ITEM_ROLLBACK:
        snprintf(label, label_size, "Rollback last update");
        snprintf(value, value_size, "%s", rollback_backup[0] ? "ready" : "none");
        break;
    case F1_ITEM_QUIT:
        snprintf(label, label_size, "Quit game");
        break;
    case F1_ITEM_SHADERS:
        snprintf(label, label_size, "Shaders");
        snprintf(value, value_size, "%s", use_gl ? ">" : "needs OpenGL");
        break;
    case F1_ITEM_MENU_COLOR:
        snprintf(label, label_size, "Menu colour");
        snprintf(value, value_size, "%s", menu_theme_current()->name);
        break;
    case F1_ITEM_SHADER_ON:
        snprintf(label, label_size, "Shader filter");
        snprintf(value, value_size, "%s", !use_gl ? "n/a" : shader_enabled ? "On" : "Off");
        break;
    case F1_ITEM_SHADER_PICK:
        snprintf(label, label_size, "Shader");
        if (!use_gl)
            snprintf(value, value_size, "n/a");
        else
        {
            int cur = gl_video_shader_current();
            snprintf(value, value_size, "%s",
                     cur >= 0 ? gl_video_shader_name(cur) : "None");
        }
        break;
    default:
        if (item >= F1_ITEM_PARAM)
        {
            int k = item - F1_ITEM_PARAM;
            snprintf(label, label_size, "%s", gl_video_param_label(k));
            snprintf(value, value_size, "%.3g", (double)gl_video_param_get(k));
        }
        else
            label[0] = 0;
        break;
    }
}

static void f1_row_text(int row, char *label, size_t label_size, char *value, size_t value_size)
{
    if (f1_tab == F1_TAB_CHEATS)
    {
        snprintf(label, label_size, "%s", cheat_rows[row].label);
        cheat_value(row, value, value_size);
        return;
    }
    f1_item_text(f1_row_item(row), label, label_size, value, value_size);
}

/* Left/Right changes these items; Enter or A runs them. */
static int f1_item_adjustable(int item)
{
    return item == F1_ITEM_SLOT || item == F1_ITEM_REWIND || item == F1_ITEM_FF ||
           item == F1_ITEM_SAVE_QUESTION || item == F1_ITEM_SHADER_ON ||
           item == F1_ITEM_SHADER_PICK || item == F1_ITEM_MENU_COLOR ||
           item >= F1_ITEM_PARAM;
}

/* Runs an item. dir is -1 or +1 from Left/Right, 0 from Enter or A. */
static void f1_item_run(int item, int dir)
{
    switch (item)
    {
    case F1_ITEM_SAVE:
        state_save_now();
        overlay_moves = 0;
        break;
    case F1_ITEM_LOAD:
        state_load_now();
        overlay_moves = 0;
        break;
    case F1_ITEM_SLOT:
        state_cycle_slot(dir ? dir : 1);
        break;
    case F1_ITEM_REWIND:
        opt_rewind = !opt_rewind;
        fb_state_rewind_set_enabled(opt_rewind);
        if (opt_rewind && !fb_state_supported())
            rewind_unavailable_notice();
        else
            state_notice(opt_rewind ? "Rewind ON" : "Rewind OFF", 1800);
        fb_trace("[RomsetBOR] rewind %s", opt_rewind ? "on" : "off");
        break;
    case F1_ITEM_FF:
    {
        char msg[64];
        opt_ff_speed = ff_speed_cycle(opt_ff_speed, dir ? dir : 1);
        snprintf(msg, sizeof(msg), "Fast-forward speed: %dx", opt_ff_speed);
        state_notice(msg, 1800);
        ff_log_event("speed", "menu");
        break;
    }
    case F1_ITEM_RESUME:
        host_action(HK_MENU);
        break;
    case F1_ITEM_SAVE_QUESTION:
        save_question_cycle(dir ? dir : 1);
        break;
    case F1_ITEM_SAVE_RESET:
    {
        char file[1200];
        save_choice_file(file, sizeof(file));
        state_notice(sc_store_reset(file) ? "Save-state choices forgotten"
                                          : "Could not reset the choices", 2000);
        break;
    }
    case F1_ITEM_UPDATES:
        update_menu_selected = 0;
        update_menu_activate();
        break;
    case F1_ITEM_UPDATE_STARTUP:
        update_menu_selected = 1;
        update_menu_activate();
        break;
    case F1_ITEM_ROLLBACK:
        update_menu_selected = 2;
        update_menu_activate();
        break;
    case F1_ITEM_QUIT:
        if (opt_quick_exit)
            fartsbor_force_quick_exit();
        quit = 1;
        break;
    case F1_ITEM_SHADERS:
        f1_shader_page = 1;
        f1_selected = 0;
        if (use_gl)
            gl_video_shader_rescan();
        else
            state_notice("Shader controls need the OpenGL video path", 2500);
        break;
    case F1_ITEM_SHADER_ON:
        if (!use_gl)
            state_notice("Shader controls need the OpenGL video path", 2500);
        else
        {
            shader_enabled = !shader_enabled;
            gl_video_set_enabled(shader_enabled);
            state_notice(shader_enabled ? "Shader filter ON" : "Shader filter OFF", 1800);
        }
        break;
    case F1_ITEM_SHADER_PICK:
        f1_shader_step(dir ? dir : 1);
        break;
    case F1_ITEM_MENU_COLOR:
    {
        int next = (menu_theme_current_index() + (dir ? dir : 1) + menu_theme_count()) %
                   menu_theme_count();
        menu_theme_set_index(next);
        if (!sc_config_set(opt_config, "menu_color", menu_theme_current()->key))
            fb_trace("menu colour: could not save '%s' to '%s'",
                     menu_theme_current()->key, opt_config);
        else
            fb_trace("menu colour: %s", menu_theme_current()->key);
        break;
    }
    default:
        if (item >= F1_ITEM_PARAM)
            f1_param_step(item - F1_ITEM_PARAM, dir);
        break;
    }
}

/* Cycles the shader on screen: None, then each shader file. Errors are shown. */
static void f1_shader_step(int dir)
{
    char err[1024] = "";
    char msg[160];
    int count, pos, n, index;

    if (!use_gl)
    {
        state_notice("Shader controls need the OpenGL video path", 2500);
        return;
    }
    count = gl_video_shader_count();
    n = count + 1;                       /* position 0 is None */
    pos = gl_video_shader_current() + 1;
    if (pos < 0 || pos >= n)
        pos = 0;
    index = (pos + dir + n) % n - 1;
    if (!gl_video_shader_select(index, err, sizeof(err)))
    {
        snprintf(msg, sizeof(msg), "Shader failed: %.120s", err[0] ? err : "unknown error");
        state_notice(msg, 4000);
        return;
    }
    snprintf(msg, sizeof(msg), "Shader: %s",
             index < 0 ? "None" : gl_video_shader_name(index));
    state_notice(msg, 1800);
}

/* Left/Right nudges a shader parameter by its step; Enter (dir 0) resets it. */
static void f1_param_step(int k, int dir)
{
    float mn = 0.0f, mx = 1.0f, st = 0.05f, v;

    if (!use_gl || k < 0 || k >= gl_video_param_count())
        return;
    if (gl_video_param_range(k, &mn, &mx, &st) && st > 0.0f)
        ;
    else
        st = (mx > mn) ? (mx - mn) / 100.0f : 0.05f;
    v = dir == 0 ? gl_video_param_default(k) : gl_video_param_get(k) + (float)dir * st;
    gl_video_param_set(k, v);
}

/* Esc or B: one step back and never quits. Game tab closes the menu. */
static void f1_back(void)
{
    if (relaunch_confirm)
    {
        relaunch_confirm = 0;
        return;
    }
    if (f1_tab == F1_TAB_SYSTEM && f1_shader_page)
    {
        f1_shader_page = 0;
        f1_selected = 2;                 /* the Shaders row */
        return;
    }
    if (f1_tab != F1_TAB_GAME)
    {
        f1_set_tab(F1_TAB_GAME);
        return;
    }
    host_action(HK_MENU);
}

/* Moves the menu to a tab and sets up that tab's state. */
static void f1_set_tab(int tab)
{
    f1_tab = (tab + F1_TAB_COUNT) % F1_TAB_COUNT;
    f1_shader_page = 0;
    relaunch_confirm = 0;
    f1_selected = 0;
    f1_move_scroll = 0;
    f1_page = f1_tab == F1_TAB_MOVES ? 1 : f1_tab == F1_TAB_CONTROLS ? 2 : 0;
    if (f1_page == 1)
    {
        f1_move_char = 0;
        f1_load_info();
        refresh_move_list();
        f1_initial_character();
        f1_build_movelist_lines();
        fb_trace("F1 moves tab: info=%d chars=%d lines=%d key='%s'",
                 f1_info_loaded && f1_info.char_count > 0, f1_info.char_count,
                 f1_line_count, f1_key);
    }
    else if (f1_page == 2)
        hk_page_open();
}

/* Window size in pixels: the overlay is drawn at this size while the menu is open. */
static void f1_window_size(int *w, int *h)
{
    int ww = 0, hh = 0;

    if (use_gl && window)
        SDL_GL_GetDrawableSize(window, &ww, &hh);
    else if (renderer)
        SDL_GetRendererOutputSize(renderer, &ww, &hh);
    if (ww <= 0)
        ww = tex_w > 0 ? tex_w : 640;
    if (hh <= 0)
        hh = tex_h > 0 ? tex_h : 480;
    *w = ww;
    *h = hh;
}

/* Whole-number scale for the 5x7 font: about 1x at 360 lines, 2x at 720, 3x at 1080. */
static int f1_scale_for(int h)
{
    int s = h / 360;
    return s < 1 ? 1 : s;
}

static void f1_note_text(char *out, size_t out_size);

typedef struct
{
    int ow, oh, s;               /* overlay size and font scale */
    int px, py, pw, ph;          /* panel */
    int tab_h, note_y;           /* tab bar, note start */
    int note_lines, note_cols;   /* wrapped note line count and width */
    int body_y, body_h;          /* rows, move list, Controls page */
    int hint_y, hint_h;          /* hint bar at the bottom */
    int hint_lines;
    char note_wrapped[768];
    char hint_wrapped[512];
} f1_layout_t;

static const char *f1_hint_text(int cols, int pad)
{
    static const char *const pad_texts[3] = {
        "D-pad Select   Left/Right Change   A Choose   LB/RB Tabs   B Back   Start Resume",
        "D-pad Select  Left/Right Change  A Choose  LB/RB Tabs  B Back",
        "D-pad  L/R Change  A OK  LB/RB Tabs  B Back",
    };
    static const char *const key_texts[3] = {
        "Up/Down Select   Left/Right Change   Enter Choose   Q/E Tabs   Esc Back   F1 Resume",
        "Up/Down Select  Left/Right Change  Enter Choose  Q/E Tabs  Esc Back",
        "Up/Dn  L/R  Enter OK  Q/E Tabs  Esc Back",
    };
    const char *const *texts = pad ? pad_texts : key_texts;
    if (cols >= (int)strlen(texts[0])) return texts[0];
    if (cols >= (int)strlen(texts[1])) return texts[1];
    return texts[2];
}

static void f1_layout(f1_layout_t *L)
{
    int s, cw, cols;
    char note[512];
    const char *hint;

    f1_window_size(&L->ow, &L->oh);
    s = L->s = f1_scale_for(L->oh);
    cw = 6 * s;
    L->px = L->ow / 25;
    L->py = L->oh / 25;
    L->pw = L->ow - 2 * L->px;
    L->ph = L->oh - 2 * L->py;
    L->tab_h = 14 * s;
    L->note_y = L->py + L->tab_h + 4 * s;
    cols = (L->pw - 4 * cw) / cw;
    if (cols < 4) cols = 4;

    /* Move list reserves the right end of the note row for its pager. */
    L->note_cols = cols;
    if (f1_tab == F1_TAB_MOVES && cols > 18)
        L->note_cols = cols - 14;
    f1_note_text(note, sizeof(note));
    L->note_lines = f1_wrap_text(note, L->note_cols, 3, L->note_wrapped,
                                 sizeof(L->note_wrapped));
    if (L->note_lines < 1) L->note_lines = 1;

    hint = f1_hint_text(cols, f1_pad_used);
    L->hint_lines = f1_wrap_text(hint, cols, 2, L->hint_wrapped,
                                 sizeof(L->hint_wrapped));
    if (L->hint_lines < 1) L->hint_lines = 1;
    L->hint_h = L->hint_lines * 8 * s + 4 * s;
    L->hint_y = L->py + L->ph - L->hint_h;
    L->body_y = L->note_y + L->note_lines * 8 * s + 4 * s;
    L->body_h = L->hint_y - 2 * s - L->body_y;
    if (L->body_h < 0)
        L->body_h = 0;
}

/* Handles Enter/A and Left/Right on a Game, Cheats or System row. */
static void f1_row_key(int dir, int activate)
{
    int item;

    if (f1_tab == F1_TAB_CHEATS)
    {
        if (activate)
            cheat_activate(f1_selected);
        else
            cheat_adjust(f1_selected, dir);
        return;
    }
    item = f1_row_item(f1_selected);
    if (activate)
        f1_item_run(item, 0);
    else if (f1_item_adjustable(item))
        f1_item_run(item, dir);
}

/* Handle one key while the F1 menu is open. Returns 1 if consumed. */
static int f1_menu_key(SDL_Keycode sym)
{
    int n;

    if (relaunch_confirm)
    {
        int answered = 0;
        if (sym == SDLK_LEFT || sym == SDLK_RIGHT || sym == SDLK_TAB)
            relaunch_yes = !relaunch_yes;
        else if (sym == SDLK_y || sym == SDLK_n)
        {
            relaunch_yes = sym == SDLK_y;
            answered = 1;
        }
        else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE)
            answered = 1;
        if (answered)
        {
            relaunch_confirm = 0;
            if (relaunch_yes)
                relaunch_confirmed();
        }
        return 1;
    }
    if ((sym == SDLK_q || sym == SDLK_e) && !(f1_page == 2 && hk_page_capturing()))
    {
        f1_set_tab(f1_tab + (sym == SDLK_e ? 1 : -1));
        return 1;
    }
    if (f1_page == 2)
    {
        if (sym != SDLK_UP && sym != SDLK_DOWN && sym != SDLK_LEFT && sym != SDLK_RIGHT &&
            sym != SDLK_RETURN && sym != SDLK_KP_ENTER && sym != SDLK_SPACE &&
            sym != SDLK_DELETE && sym != SDLK_BACKSPACE)
            return 0;                   /* function keys keep working */
        if (!hk_page_key(sym))
            f1_set_tab(F1_TAB_GAME);
        return 1;
    }
    if (f1_page == 1)
    {
        f1_layout_t L;
        int visible;

        f1_layout(&L);
        visible = L.body_h / (8 * L.s);
        if (visible < 1) visible = 1;
        if (sym == SDLK_UP) { f1_move_scroll--; f1_clamp_scroll(visible); return 1; }
        if (sym == SDLK_DOWN) { f1_move_scroll++; f1_clamp_scroll(visible); return 1; }
        if (sym == SDLK_PAGEUP) { f1_move_scroll -= visible; f1_clamp_scroll(visible); return 1; }
        if (sym == SDLK_PAGEDOWN) { f1_move_scroll += visible; f1_clamp_scroll(visible); return 1; }
        if (sym == SDLK_HOME) { f1_move_scroll = 0; return 1; }
        if (sym == SDLK_END) { f1_move_scroll = f1_line_count; f1_clamp_scroll(visible); return 1; }
        if (sym == SDLK_LEFT || sym == SDLK_RIGHT)
        {
            if (f1_info_loaded && f1_info.char_count > 1)
            {
                f1_move_char += (sym == SDLK_RIGHT) ? 1 : -1;
                if (f1_move_char < 0) f1_move_char = f1_info.char_count - 1;
                if (f1_move_char >= f1_info.char_count) f1_move_char = 0;
                f1_build_movelist_lines();
            }
            else if (!f1_info_loaded)
            {
                overlay_player = (overlay_player + (sym == SDLK_RIGHT ? 1 : 3)) % 4;
                refresh_move_list();
                f1_build_movelist_lines();
            }
            return 1;
        }
        if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_BACKSPACE)
        {
            f1_set_tab(F1_TAB_GAME);
            return 1;
        }
        return 1;
    }

    n = f1_row_count();
    if (n <= 0)
        return 0;
    if (f1_selected >= n)
        f1_selected = n - 1;
    if (sym == SDLK_UP)
    {
        f1_selected = (f1_selected + n - 1) % n;
        return 1;
    }
    if (sym == SDLK_DOWN)
    {
        f1_selected = (f1_selected + 1) % n;
        return 1;
    }
    if (sym == SDLK_LEFT || sym == SDLK_RIGHT)
    {
        f1_row_key(sym == SDLK_RIGHT ? 1 : -1, 0);
        return 1;
    }
    if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE)
    {
        f1_row_key(0, 1);
        return 1;
    }
    return 0;
}

/* Handle one key while the F1 options menu is open. Returns 1 if consumed. */
static int update_menu_key(SDL_Keycode sym)
{
    if (!ROMSETBOR_SELF_UPDATE || su_is_studio_launch())
        return 0;
    if (update_menu_page == UM_PAGE_MENU)
    {
        if (sym == SDLK_UP)
        {
            update_menu_selected = (update_menu_selected + 2) % 3;
            return 1;
        }
        if (sym == SDLK_DOWN)
        {
            update_menu_selected = (update_menu_selected + 1) % 3;
            return 1;
        }
        if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE)
        {
            update_menu_activate();
            return 1;
        }
        return 0;
    }
    if (update_menu_page == UM_PAGE_CONFIRM || update_menu_page == UM_PAGE_ROLLBACK_CONFIRM)
    {
        if (sym == SDLK_LEFT || sym == SDLK_RIGHT || sym == SDLK_TAB)
        {
            update_menu_yes = !update_menu_yes;
            return 1;
        }
        if (sym == SDLK_y)
        {
            update_menu_confirm_yes();
            return 1;
        }
        if (sym == SDLK_n || sym == SDLK_ESCAPE ||
            sym == SDLK_BACKSPACE)
        {
            update_menu_page = UM_PAGE_MENU;
            return 1;
        }
        if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE)
        {
            if (update_menu_yes)
                update_menu_confirm_yes();
            else
                update_menu_page = UM_PAGE_MENU;
            return 1;
        }
        return 1;
    }
    /* INFO / ERROR page */
    if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE ||
        sym == SDLK_ESCAPE || sym == SDLK_BACKSPACE)
    {
        update_menu_page = UM_PAGE_MENU;
        return 1;
    }
    return 1;
}

/* What a function key or its gamepad shortcut does (F1-F12). */
static void host_action(int function)
{
    switch (function)
    {
    case HK_MENU:
    {
        int was_ff = ff_active;
        overlay_moves = !overlay_moves;
        relaunch_confirm = 0;
        refresh_rollback_backup();
        update_menu_page = UM_PAGE_MENU;
        f1_selected = 0;
        f1_tab = F1_TAB_GAME;
        f1_shader_page = 0;
        f1_page = 0;
        if (overlay_moves && use_gl)
            gl_video_shader_rescan();
        f1_move_scroll = 0;
        if (overlay_moves)
        {
            ff_latched = 0;
            ff_prev = 0;
            ff_active = 0;
            if (was_ff)
                ff_log_event("off", "menu");
            refresh_move_list();
        }

        break;
    }
    case HK_INPUTS:
        overlay_inputs = !overlay_inputs;
        break;
    case HK_SAVE:
        state_save_now();
        fb_trace("hotkey F5: save state slot %d", state_slot);
        break;
    case HK_SLOT:
        state_cycle_slot(1);
        fb_trace("hotkey F6: state slot %d", state_slot);
        break;
    case HK_LOAD:
        state_load_now();
        fb_trace("hotkey F7: load state slot %d", state_slot);
        break;
    case HK_RECORD:
        record_toggle();
        fb_trace("hotkey F9: recording %s", video_record_active() ? "on" : "off");
        break;
    case HK_SCREENSHOT:
        do_manual_screenshot();
        fb_trace("hotkey F12: screenshot");
        break;
    case HK_FULLSCREEN:
        toggle_fullscreen();
        fb_trace("hotkey F11: fullscreen");
        break;
    case HK_SHADER_NEXT:
    {
        if (use_gl)
        {
            char name[128] = "";
            char err[512] = "";
            if (gl_video_cycle_preset(name, sizeof(name), err, sizeof(err)))
                snprintf(notice_text, sizeof(notice_text), "Shader: %s", name);
            else
                snprintf(notice_text, sizeof(notice_text), "Shader failed: %s", err);
            fb_trace("hotkey F3: %s", notice_text);
        }
        else
        {
            snprintf(notice_text, sizeof(notice_text),
                     "Shaders need --video-driver gl");
            fb_trace("hotkey F3: no GL renderer");
        }
        notice_until = SDL_GetTicks() + 2500;

        break;
    }
    case HK_SHADER_TOGGLE:
    {
        if (use_gl)
        {
            shader_enabled = !shader_enabled;
            gl_video_set_enabled(shader_enabled);
            snprintf(notice_text, sizeof(notice_text), "Shader %s",
                     shader_enabled ? "ON" : "OFF");
            fb_trace("hotkey F4: shader %s", shader_enabled ? "on" : "off");
        }
        else
        {
            snprintf(notice_text, sizeof(notice_text),
                     "Shaders unavailable with the SDL renderer");
            fb_trace("hotkey F4: no GL renderer");
        }
        notice_until = SDL_GetTicks() + 2000;

        break;
    }
    default:
        break;
    }
}

/* Gamepad shortcuts and, while F1 is open, pad navigation. */
static void handle_pads(void)
{
    static int was_open;
    unsigned pressed, nav;
    const char *hint;
    int f;

    ob_input_refresh();
    hk_update(overlay_moves);
    pressed = hk_pressed();
    nav = hk_nav();
    for (f = 0; f < HK_COUNT; f++)
    {
        if (!(pressed & (1u << f)))
            continue;
        fprintf(stderr, "[RomsetBOR] gamepad: %s\n", hk_name(f));
        if (f == HK_QUIT)
        {
            if (opt_quick_exit)
                fartsbor_force_quick_exit();
            quit = 1;
        }
        else if (f == HK_REWIND)
        {
            if (!opt_rewind)
                state_notice("Rewind is off (turn it on in the F1 menu)", 2500);
        }
        else if (f != HK_FAST_FORWARD)      /* held: read in the main loop */
            host_action(f);
    }
    if ((hint = hk_hold_hint()) != NULL)
        state_notice(hint, 150);

    if (nav)
        f1_pad_used = 1;
    if (overlay_moves && nav && !quit)
    {
        unsigned tabs = nav & (HK_NAV_TAB_PREV | HK_NAV_TAB_NEXT);
        nav &= ~tabs;
        if (tabs && update_menu_page == UM_PAGE_MENU && !(f1_page == 2 && hk_page_capturing()))
            f1_set_tab(f1_tab + ((tabs & HK_NAV_TAB_NEXT) ? 1 : -1));
        if (update_menu_page == UM_PAGE_MENU && f1_page == 2)
        {
            if (nav & HK_NAV_CLOSE)
            {
                if (!hk_page_capturing())
                    host_action(HK_MENU);
            }
            else if (!hk_page_nav(nav))
                f1_set_tab(F1_TAB_GAME);
        }
        else
        {
            static const struct { unsigned nav; SDL_Keycode sym; } keys[] = {
                { HK_NAV_UP, SDLK_UP }, { HK_NAV_DOWN, SDLK_DOWN },
                { HK_NAV_LEFT, SDLK_LEFT }, { HK_NAV_RIGHT, SDLK_RIGHT },
                { HK_NAV_PAGEUP, SDLK_PAGEUP }, { HK_NAV_PAGEDOWN, SDLK_PAGEDOWN },
                { HK_NAV_OK, SDLK_RETURN }
            };
            int i;
            for (i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])) && overlay_moves; i++)
            {
                if (!(nav & keys[i].nav))
                    continue;
                if (update_menu_page == UM_PAGE_MENU)
                    f1_menu_key(keys[i].sym);
                else
                    update_menu_key(keys[i].sym);
            }
            if (nav & (HK_NAV_BACK | HK_NAV_CLOSE))
            {
                if (overlay_moves && update_menu_page != UM_PAGE_MENU)
                    update_menu_key(SDLK_ESCAPE);
                else if (overlay_moves && (nav & HK_NAV_BACK))
                    f1_back();
                else if (overlay_moves)
                    host_action(HK_MENU);
            }
        }
    }
    /* a button used in the menu must not reach the game as it resumes */
    if (was_open != overlay_moves)
        hk_latch();
    was_open = overlay_moves;
}

static void handle_events(void)
{
    SDL_Event e;

    while (SDL_PollEvent(&e))
    {
        ob_input_handle_event(&e);
        switch (e.type)
        {
        case SDL_QUIT:
            quit = 1;
            break;
        case SDL_KEYDOWN:
            if (e.key.repeat)
                break;
            f1_pad_used = 0;
            if (overlay_moves && f1_page == 2 && hk_page_capturing())
                hk_page_key(e.key.keysym.sym);      /* only Esc does anything */
            else if (opt_quick_exit && e.key.keysym.sym == quick_exit_keycode)
            {
                fartsbor_force_quick_exit();
                quit = 1;
            }
            else if (e.key.keysym.sym == SDLK_ESCAPE)
            {
                /* Esc never quits from the F1 menu: it goes back one step */
                if (overlay_moves && update_menu_page != UM_PAGE_MENU)
                    update_menu_page = UM_PAGE_MENU;
                else if (overlay_moves)
                    f1_back();
                else
                    quit = 1;
            }
            else if (e.key.keysym.sym == SDLK_F11 ||
                     (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))
                host_action(HK_FULLSCREEN);
            else if (e.key.keysym.sym == SDLK_F1)
                host_action(HK_MENU);
            else if (e.key.keysym.sym == SDLK_F2)
                host_action(HK_INPUTS);
            else if (e.key.keysym.sym == SDLK_F5)
                host_action(HK_SAVE);
            else if (e.key.keysym.sym == SDLK_F6)
                host_action(HK_SLOT);
            else if (e.key.keysym.sym == SDLK_F7)
                host_action(HK_LOAD);
            else if (overlay_moves &&
                     (update_menu_page == UM_PAGE_MENU
                          ? f1_menu_key(e.key.keysym.sym)
                          : update_menu_key(e.key.keysym.sym)))
            {
                /* consumed by the F1 options menu */
            }
            else if (e.key.keysym.sym == SDLK_F9)
                host_action(HK_RECORD);
            else if (e.key.keysym.sym == SDLK_F12)
                host_action(HK_SCREENSHOT);
            else if (e.key.keysym.sym == SDLK_F3)
                host_action(HK_SHADER_NEXT);
            else if (e.key.keysym.sym == SDLK_F4)
                host_action(HK_SHADER_TOGGLE);
            else if (overlay_moves && e.key.keysym.sym >= SDLK_1 &&
                     e.key.keysym.sym <= SDLK_4)
            {
                overlay_player = (int)(e.key.keysym.sym - SDLK_1);
                refresh_move_list();
                if (f1_page == 1)
                {
                    f1_load_info();
                    f1_initial_character();
                    f1_build_movelist_lines();
                }
            }
            break;
        default:
            break;
        }
    }
}

static void overlay_wrap(const char *src, char *dst, size_t dstsize, int cols, int maxlines)
{
    size_t o = 0;
    int line = 0, col = 0;
    const char *p;

    if (!dst || !dstsize)
        return;
    dst[0] = 0;
    if (!src || cols < 4 || maxlines < 1)
        return;
    for (p = src; *p; p++)
    {
        unsigned char c = (unsigned char)*p;
        if (c == '\r')
            continue;
        if (c == '\n')
        {
            if (line + 1 >= maxlines)
                break;
            if (o + 2 >= dstsize)
                break;
            dst[o++] = '\n';
            line++;
            col = 0;
            continue;
        }
        if (c == '\t')
            c = ' ';
        if (c < 32 || c > 126)
            c = '?';
        if (col >= cols)
        {
            if (line + 1 >= maxlines)
                break;
            if (o + 2 >= dstsize)
                break;
            dst[o++] = '\n';
            line++;
            col = 0;
        }
        if (o + 2 >= dstsize)
            break;
        dst[o++] = (char)c;
        col++;
    }
    dst[o] = 0;
}

static void draw_update_overlay(void)
{
    int updates_enabled = ROMSETBOR_SELF_UPDATE && !su_is_studio_launch();

    if (!overlay_moves || !updates_enabled)
        return;
    if (update_menu_page == UM_PAGE_MENU)
        return; /* drawn by draw_f1_overlay() together with the state entries */
    {
        char body[12000];
        char wrapped[12000];
        int s = f1_scale_for(overlay.height);
        int cols = (overlay.width - 20 * s) / (6 * s);
        int maxlines = (overlay.height - 20 * s) / (8 * s);
        size_t used = 0;
        int modal_y = 20 * s;
        const menu_theme_t *t = menu_theme_current();

        body[0] = 0;
#define BODY_APPEND(...) do { \
            if (used < sizeof(body)) { \
                int _n = snprintf(body + used, sizeof(body) - used, __VA_ARGS__); \
                if (_n > 0) used += (size_t)_n; \
                if (used >= sizeof(body)) used = sizeof(body) - 1; \
            } \
        } while (0)
        if (update_menu_page == UM_PAGE_CONFIRM)
        {
            BODY_APPEND("RomsetBOR update available\n");
            BODY_APPEND("Installed: %s\n", update_menu_check.installed);
            BODY_APPEND("Latest: %s (%s)\n", update_menu_check.latest,
                        update_menu_check.release.tag);
            BODY_APPEND("Asset: %s\n", update_menu_check.asset_name);
            BODY_APPEND("Release notes:\n%s\n",
                        update_menu_check.release.notes[0] ?
                            update_menu_check.release.notes : "(none)");
            BODY_APPEND("Save states (F5/F7) from this version will not load after updating. In-game saves and high scores are kept.\n");
            BODY_APPEND("Download and install this update?\n");
            BODY_APPEND("%s Yes    %s No\n",
                        update_menu_yes ? ">" : " ", update_menu_yes ? " " : ">");
            BODY_APPEND("Left/Right: choose  Enter: confirm  Esc/N: cancel");
        }
        else if (update_menu_page == UM_PAGE_INFO)
        {
            BODY_APPEND("RomsetBOR update check\n");
            BODY_APPEND("Installed: %s\n", update_menu_check.installed);
            BODY_APPEND("Latest: %s (%s)\n", update_menu_check.latest,
                        update_menu_check.release.tag);
            BODY_APPEND("Release notes:\n%s\n",
                        update_menu_check.release.notes[0] ?
                            update_menu_check.release.notes : "(none)");
            BODY_APPEND("Already up to date.  Enter/Esc: close");
        }
        else if (update_menu_page == UM_PAGE_ERROR)
        {
            BODY_APPEND("RomsetBOR self-update\n%s\nEnter/Esc: close",
                        update_menu_message);
        }
        else if (update_menu_page == UM_PAGE_ROLLBACK_CONFIRM)
        {
            BODY_APPEND("RomsetBOR rollback\n%s\n", update_menu_message);
            BODY_APPEND("Current engine files will be restored after the engine exits.\n");
            BODY_APPEND("%s Yes    %s No\n",
                        update_menu_yes ? ">" : " ", update_menu_yes ? " " : ">");
            BODY_APPEND("Left/Right: choose  Enter: confirm  Esc/N: cancel");
        }
#undef BODY_APPEND
        overlay_wrap(body, wrapped, sizeof(wrapped), cols, maxlines);
        ob_overlay_rect(&overlay, 0, 0, overlay.width, overlay.height, t->panel);
        ob_overlay_text(&overlay, 10 * s, modal_y, wrapped, t->text, s);
    }
}

static void draw_ff_triangle(int x, int y, int w, int h, uint32_t color)
{
    int row;
    for (row = 0; row < h; row++)
    {
        int d = row < h / 2 ? row : h - 1 - row;
        int len = (w * (d + 1)) / (h / 2 + 1);
        if (len < 1)
            len = 1;
        ob_overlay_rect(&overlay, x, y + row, len, 1, color);
    }
}

static void draw_ff_indicator(void)
{
    char label[16];
    int text_w, box_w, x, y = 4;
    const menu_theme_t *t = menu_theme_current();

    if (!ff_active)
        return;
    snprintf(label, sizeof(label), "%dx", opt_ff_speed);
    text_w = ob_overlay_text_width(label, 1);
    box_w = 8 + 12 + 5 + text_w + 8;
    x = tex_w - box_w - 6;
    if (x < 4)
        x = 4;
    ob_overlay_rect(&overlay, x, y, box_w, 18, t->panel);
    draw_ff_triangle(x + 8, y + 5, 5, 8, t->accent);
    draw_ff_triangle(x + 14, y + 5, 5, 8, t->accent);
    ob_overlay_text(&overlay, x + 25, y + 6, label, t->text, 1);
}

/* F1 menu drawing: a dark panel with tabs, rows and a hint bar. Everything is
 * drawn at window size with an integer font scale, so it stays sharp. */

static void f1_note_text(char *out, size_t out_size)
{
    static const char *const notes[F1_TAB_COUNT] = {
        "Save/load pause the game until you resume.",
        "Player 1. Rows marked next start apply after restart.",
        NULL,
        "Gamepad shortcuts. Choose a row, press the new button.",
        "Settings for RomsetBOR itself.",
    };

    if (f1_tab == F1_TAB_MOVES)
        snprintf(out, out_size, "%s", f1_title[0] ? f1_title : "MOVE LIST");
    else if (f1_tab == F1_TAB_CHEATS && f1_selected < cheat_count() &&
             cheat_rows[f1_selected].kind == CHEAT_ROW_WEAPON)
        snprintf(out, out_size, "%s",
                 "Left/Right choose, Enter gives it to player 1.");
    else if (f1_tab == F1_TAB_CHEATS && f1_selected < cheat_count() &&
             cheat_rows[f1_selected].restart_flag &&
             !strcmp(cheat_rows[f1_selected].restart_flag, "--unlock-secrets"))
        snprintf(out, out_size, "%s",
                 "Unlock changes saves and restarts the game.");
    else if (f1_tab == F1_TAB_SYSTEM && f1_shader_page)
        snprintf(out, out_size, "%s", use_gl
                 ? "Shaders: Left/Right change, Enter reset. Esc: back."
                 : "Shader controls need OpenGL. Esc: back.");
    else
        snprintf(out, out_size, "%s", notes[f1_tab]);
}

static void draw_f1_rows(const f1_layout_t *L)
{
    int s = L->s, cw = 6 * s, rh = 14 * s, hh = rh - 2 * s;
    int count = f1_row_count(), visible, first, i;
    int avail = (L->pw - 8 * cw) / cw;
    const menu_theme_t *t = menu_theme_current();

    if (count <= 0)
        return;
    if (avail < 8)
        avail = 8;
    if (f1_selected >= count)
        f1_selected = count - 1;
    visible = L->body_h / rh;
    if (visible < 1)
        return;
    if (visible > count)
        visible = count;
    first = f1_selected - visible / 2;
    if (first > count - visible)
        first = count - visible;
    if (first < 0)
        first = 0;
    for (i = first; i < first + visible; i++)
    {
        int ry = L->body_y + (i - first) * rh;
        int sel = i == f1_selected;
        uint32_t fg = sel ? t->selected_text : t->text;
        char label[160], value[96], flabel[160], fvalue[96];
        char la[512], va[512];
        int lraw, vraw, lallow, vallow;

        f1_row_text(i, label, sizeof(label), value, sizeof(value));
        f1_ascii_copy(label, la, sizeof(la));
        f1_ascii_copy(value, va, sizeof(va));
        lraw = (int)strlen(la);
        vraw = (int)strlen(va);
        if (!vraw)
        {
            f1_fit_text(label, avail, flabel, sizeof(flabel));
            fvalue[0] = 0;
        }
        else if (lraw + vraw + 2 <= avail)
        {
            snprintf(flabel, sizeof(flabel), "%s", la);
            snprintf(fvalue, sizeof(fvalue), "%s", va);
        }
        else
        {
            lallow = lraw;
            if (lallow > avail / 2)
                lallow = avail / 2;
            vallow = avail - lallow - 2;
            if (vallow < 6)
            {
                vallow = 6;
                lallow = avail - vallow - 2;
                if (lallow < 1)
                    lallow = 1;
            }
            f1_fit_text(label, lallow, flabel, sizeof(flabel));
            f1_fit_text(value, vallow, fvalue, sizeof(fvalue));
        }
        if (sel)
            ob_overlay_rect(&overlay, L->px + 2 * cw, ry, L->pw - 4 * cw, hh, t->accent);
        ob_overlay_text(&overlay, L->px + 4 * cw, ry + (hh - 7 * s) / 2, flabel, fg, s);
        if (fvalue[0])
            ob_overlay_text(&overlay, L->px + L->pw - 4 * cw - ob_overlay_text_width(fvalue, s),
                            ry + (hh - 7 * s) / 2, fvalue, fg, s);
    }
}

static void draw_f1_moves(const f1_layout_t *L)
{
    int s = L->s, ch = 8 * s, cw = 6 * s;
    int visible = L->body_h / ch, count, i;
    int cols = (L->pw - 8 * cw) / cw;
    const menu_theme_t *t = menu_theme_current();

    if (cols < 4)
        cols = 4;
    if (visible < 1)
        visible = 1;
    f1_clamp_scroll(visible);
    count = f1_line_count - f1_move_scroll;
    if (count > visible)
        count = visible;
    for (i = 0; i < count; i++)
    {
        const char *ln = f1_lines[f1_move_scroll + i];
        char fit[256];
        uint32_t color = strstr(ln, " ?") ? t->warning : t->text;
        f1_fit_text(ln, cols, fit, sizeof(fit));
        ob_overlay_text(&overlay, L->px + 4 * cw, L->body_y + i * ch, fit, color, s);
    }
    if (f1_line_count > visible)
    {
        char pager[64];
        snprintf(pager, sizeof(pager), "%d-%d/%d", f1_move_scroll + 1,
                 f1_move_scroll + count, f1_line_count);
        ob_overlay_text(&overlay, L->px + L->pw - 2 * cw - ob_overlay_text_width(pager, s),
                        L->note_y, pager, t->accent, s);
    }
}

static void draw_f1_menu(const f1_layout_t *L)
{
    int s = L->s, cw = 6 * s;
    int i, x, cols, padw;
    const menu_theme_t *t = menu_theme_current();
    uint32_t border = t->border;

    /* panel and border */
    ob_overlay_rect(&overlay, L->px, L->py, L->pw, L->ph, t->panel);
    ob_overlay_rect(&overlay, L->px, L->py, L->pw, s, border);
    ob_overlay_rect(&overlay, L->px, L->py + L->ph - s, L->pw, s, border);
    ob_overlay_rect(&overlay, L->px, L->py, s, L->ph, border);
    ob_overlay_rect(&overlay, L->px + L->pw - s, L->py, s, L->ph, border);

    /* tab bar: the active tab is the panel colour with an accent underline */
    ob_overlay_rect(&overlay, L->px, L->py, L->pw, L->tab_h, t->bar);
    padw = 4 * cw;
    for (i = 0, cols = 0; i < F1_TAB_COUNT; i++)
        cols += ob_overlay_text_width(f1_tab_names[i], s) + padw;
    if (cols > L->pw - 2 * cw)
        padw = 2 * cw;
    x = L->px + cw;
    for (i = 0; i < F1_TAB_COUNT; i++)
    {
        int tw = ob_overlay_text_width(f1_tab_names[i], s) + padw;
        int on = i == f1_tab;

        if (on)
        {
            ob_overlay_rect(&overlay, x, L->py, tw, L->tab_h, t->panel);
            ob_overlay_rect(&overlay, x, L->py + L->tab_h - s, tw, s, t->accent);
        }
        ob_overlay_text(&overlay, x + padw / 2, L->py + (L->tab_h - 7 * s) / 2,
                        f1_tab_names[i], on ? t->accent : t->tab_text, s);
        x += tw;
    }

    /* note line(s), already wrapped to the panel and tab by f1_layout */
    ob_overlay_text(&overlay, L->px + 2 * cw, L->note_y, L->note_wrapped,
                    t->note_text, s);

    /* body */
    if (f1_tab == F1_TAB_MOVES)
        draw_f1_moves(L);
    else if (f1_tab == F1_TAB_CONTROLS)
        hk_page_draw(&overlay, L->px, L->body_y, L->pw, L->body_h, s);
    else
        draw_f1_rows(L);

    /* restart confirm (cheats that need the game to start again) */
    if (relaunch_confirm)
    {
        int lh = 8 * s, bw = L->pw * 2 / 3, bh = 8 * lh;
        int bx = L->px + (L->pw - bw) / 2, by = L->body_y + (L->body_h - bh) / 2;
        int yes_x = bx + bw / 4, no_x = bx + bw / 2 + bw / 8, bwidth;
        int dcols = (bw - 4 * cw) / cw;
        char line[256];

        if (dcols < 8)
            dcols = 8;
        ob_overlay_rect(&overlay, bx - s, by - s, bw + 2 * s, bh + 2 * s, border);
        ob_overlay_rect(&overlay, bx, by, bw, bh, t->panel);
        f1_fit_text("Restart the game to apply this", dcols, line, sizeof(line));
        ob_overlay_text(&overlay, bx + 2 * cw, by + lh, line, t->text, s);
        f1_fit_text("Unsaved progress is lost.", dcols, line, sizeof(line));
        ob_overlay_text(&overlay, bx + 2 * cw, by + 2 * lh, line, t->warning, s);
        f1_fit_text("Restart the game now?", dcols, line, sizeof(line));
        ob_overlay_text(&overlay, bx + 2 * cw, by + 3 * lh, line, t->text, s);
        if (cheat_rows[relaunch_row].restart_flag &&
            !strcmp(cheat_rows[relaunch_row].restart_flag, "--unlock-secrets"))
        {
            f1_fit_text("Unlocking secrets changes save files.", dcols, line, sizeof(line));
            ob_overlay_text(&overlay, bx + 2 * cw, by + 4 * lh, line, t->warning, s);
        }
        else if (cheat_rows[relaunch_row].restart_flag &&
                 !strcmp(cheat_rows[relaunch_row].restart_flag, "--start-as"))
        {
            char msg[256];
            snprintf(msg, sizeof(msg), "Character: %s",
                     cheat_start_as[0] ? cheat_start_as : "Random");
            f1_fit_text(msg, dcols, line, sizeof(line));
            ob_overlay_text(&overlay, bx + 2 * cw, by + 4 * lh, line, t->warning, s);
        }
        bwidth = ob_overlay_text_width("Yes", s) + 4 * cw;
        if (relaunch_yes)
            ob_overlay_rect(&overlay, yes_x, by + 6 * lh, bwidth, lh + s, t->accent);
        ob_overlay_text(&overlay, yes_x + 2 * cw, by + 6 * lh + s, "Yes",
                        relaunch_yes ? t->selected_text : t->text, s);
        if (!relaunch_yes)
            ob_overlay_rect(&overlay, no_x, by + 6 * lh, bwidth, lh + s, t->accent);
        ob_overlay_text(&overlay, no_x + 2 * cw, by + 6 * lh + s, "No",
                        relaunch_yes ? t->text : t->selected_text, s);
    }

    /* hint bar, wrapped/shortened to fit the panel width */
    ob_overlay_rect(&overlay, L->px, L->hint_y, L->pw, L->hint_h, t->bar);
    ob_overlay_text(&overlay, L->px + 2 * cw,
                    L->hint_y + (L->hint_h - L->hint_lines * 8 * s) / 2,
                    L->hint_wrapped, t->hint_text, s);
}


static void draw_overlays(void)
{
    int p;
    int notice = notice_until && SDL_GetTicks() < notice_until;
    int ow = tex_w, oh = tex_h;
    const menu_theme_t *t = menu_theme_current();

    if (!overlay_moves && !overlay_inputs && !notice && !ff_active)
        return;
    if (overlay_moves)
        f1_window_size(&ow, &oh);     /* the menu is drawn at window size */
    if (overlay.width != ow || overlay.height != oh || (!use_gl && !overlay.texture))
        if (!ob_overlay_resize(&overlay, ow > 0 ? ow : 320, oh > 0 ? oh : 240))
            return;

    ob_overlay_clear(&overlay);

    if (overlay_moves)
    {
        f1_layout_t L;

        f1_layout(&L);
        draw_f1_menu(&L);
        if (overlay_inputs)
        {
            int s = L.s, base = L.oh - 10 * s - 4 * 10 * s;

            ob_overlay_rect(&overlay, 0, base - 2 * s, L.ow, L.oh - base + 2 * s, t->inputs_bg);
            ob_overlay_text(&overlay, 4 * s, base, "INPUTS (F2)", t->inputs_title, s);
            for (p = 0; p < MAX_PORTS; p++)
            {
                char line[256];
                char log[200];
                ob_input_log_text(p, log, sizeof(log));
                snprintf(line, sizeof(line), "P%d: %s", p + 1, log[0] ? log : "-");
                ob_overlay_text(&overlay, 4 * s, base + (9 + p * 9) * s, line, t->inputs_text, s);
            }
        }
        if (notice)
        {
            int s = L.s;
            int tw = ob_overlay_text_width(notice_text, s) + 12 * s;

            ob_overlay_rect(&overlay, 2 * s, 2 * s, tw, 11 * s, t->notice_bg);
            ob_overlay_text(&overlay, 6 * s, 4 * s, notice_text, t->notice_text, s);
        }
        draw_update_overlay();
    }
    else
    {
        if (overlay_inputs)
        {
            int base = tex_h - 10 - 4 * 10;
            ob_overlay_rect(&overlay, 0, base - 2, tex_w, tex_h - base + 2, t->inputs_bg);
            ob_overlay_text(&overlay, 4, base, "INPUTS (F2)", t->inputs_title, 1);
            for (p = 0; p < MAX_PORTS; p++)
            {
                char line[256];
                char log[200];
                ob_input_log_text(p, log, sizeof(log));
                snprintf(line, sizeof(line), "P%d: %s", p + 1, log[0] ? log : "-");
                ob_overlay_text(&overlay, 4, base + 9 + p * 9, line, t->inputs_text, 1);
            }
        }

        if (notice)
        {
            int tw = ob_overlay_text_width(notice_text, 1) + 12;
            ob_overlay_rect(&overlay, 4, 4, tw, 16, t->notice_bg);
            ob_overlay_text(&overlay, 10, 9, notice_text, t->notice_text, 1);
        }

        draw_ff_indicator();
    }

    if (use_gl)
    {
        if (overlay_moves)
            gl_video_present_menu_overlay(overlay.pixels, overlay.width, overlay.height);
        else
            gl_video_present_overlay(overlay.pixels, overlay.width, overlay.height);
    }
    else
    {
        render_game();
        ob_overlay_present(&overlay);
    }
}

/* -------------------------------------------------------- options/config */

static char *opt_trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static void canonical_key(char *dst, size_t size, const char *src)
{
    size_t n = 0;
    for (; src && *src && n + 1 < size; src++)
    {
        unsigned char c = (unsigned char)*src;
        if (c == '-')
            c = '_';
        dst[n++] = (char)tolower(c);
    }
    dst[n] = 0;
}

static int bool_value(const char *value)
{
    char buf[32];
    size_t i;
    snprintf(buf, sizeof(buf), "%s", value ? value : "");
    for (i = 0; buf[i]; i++)
        buf[i] = (char)tolower((unsigned char)buf[i]);
    return !strcmp(buf, "1") || !strcmp(buf, "on") || !strcmp(buf, "yes") ||
           !strcmp(buf, "true") || !strcmp(buf, "enabled");
}

static int set_option(const char *key0, const char *value)
{
    char key[128];
    canonical_key(key, sizeof(key), key0);
    if (!value)
        value = "";

    if (!strcmp(key, "engine"))
        snprintf(opt_engine, sizeof(opt_engine), "%s", value);
    else if (!strcmp(key, "known_games"))
        opt_known_games = bool_value(value);
    else if (!strcmp(key, "no_known_games"))
        opt_known_games = !bool_value(value);
    else if (!strcmp(key, "save_state_question"))
    {
        int mode = sc_mode_parse(value);
        if (mode < 0)
            fprintf(stderr, "warning: save_state_question must be ask, always or never, not '%s'\n",
                    value);
        else
            opt_save_question = mode;
    }
    else if (!strcmp(key, "menu_color") || !strcmp(key, "menu_colour") ||
             !strcmp(key, "menu_theme"))
    {
        int theme = menu_theme_parse(value);
        if (theme < 0)
            fprintf(stderr, "warning: menu_color must be one of Amber, Blue, Green, Red, "
                            "Purple, Light, High contrast, not '%s'\n", value);
        else
            menu_theme_set_index(theme);
    }
    else if (!strncmp(key, "pad_", 4))
        hk_config_set(key, value);
    else if (!strcmp(key, "netplay"))
        opt_netplay = bool_value(value);
    else if (!strcmp(key, "attract"))
        opt_attract = bool_value(value);
    else if (!strcmp(key, "replay"))
        opt_replay = bool_value(value);
    else if (!strcmp(key, "fullscreen"))
        opt_fullscreen = bool_value(value);
    else if (!strcmp(key, "scale"))
        opt_scale = atoi(value) > 0 ? atoi(value) : 1;
    else if (!strcmp(key, "gamma"))
        snprintf(opt_gamma, sizeof(opt_gamma), "%d", atoi(value));
    else if (!strcmp(key, "analog"))
        opt_analog = bool_value(value);
    else if (!strcmp(key, "rumble"))
        opt_rumble = bool_value(value);
    else if (!strcmp(key, "save_dir"))
        snprintf(save_dir, sizeof(save_dir), "%s", value);
    else if (!strcmp(key, "controls"))
        snprintf(opt_controls, sizeof(opt_controls), "%s", value);
    else if (!strcmp(key, "allow_cheats"))
        opt_allow_cheats = bool_value(value);
    else if (!strcmp(key, "skip_intro"))
        opt_skip_intro = bool_value(value);
    else if (!strcmp(key, "auto_start"))
        opt_auto_start = bool_value(value);
    else if (!strcmp(key, "fast_forward_key") || !strcmp(key, "ff_key"))
        snprintf(opt_ff_key, sizeof(opt_ff_key), "%s", value);
    else if (!strcmp(key, "ff_speed") || !strcmp(key, "fast_forward_speed") ||
             !strcmp(key, "fastforward_speed"))
    {
        int n = atoi(value);
        opt_ff_speed = n <= 2 ? 2 : (n <= 4 ? 4 : 8);
    }
    else if (!strcmp(key, "ff_toggle") || !strcmp(key, "fast_forward_toggle"))
        opt_ff_toggle = bool_value(value);
    else if (!strcmp(key, "fast_forward_allow_automation") ||
             !strcmp(key, "allow_fast_forward") ||
             !strcmp(key, "ff_allow_automation") ||
             !strcmp(key, "fast_forward_always"))
        opt_ff_allow_automation = bool_value(value);
    else if (!strcmp(key, "quick_exit"))
        opt_quick_exit = bool_value(value);
    else if (!strcmp(key, "quick_exit_key"))
        snprintf(opt_quick_exit_key, sizeof(opt_quick_exit_key), "%s", value);
    else if (!strcmp(key, "rewind"))
        opt_rewind = bool_value(value);
    else if (!strcmp(key, "rewind_key"))
        snprintf(opt_rewind_key, sizeof(opt_rewind_key), "%s", value);
    else if (!strcmp(key, "state_slot") || !strcmp(key, "savestate_slot"))
    {
        int n = atoi(value);
        if (n >= 1 && n <= FB_STATE_SLOTS)
            opt_state_slot = n;
    }
    else if (!strcmp(key, "skip_outro"))
        opt_skip_outro = bool_value(value);
    else if (!strcmp(key, "skip_endings"))
        opt_skip_endings = bool_value(value);
    else if (!strcmp(key, "check_updates_at_startup") || !strcmp(key, "check_updates"))
        opt_check_updates_at_startup = bool_value(value);
    else if (!strcmp(key, "cheat_lives"))
        opt_cheat_lives = bool_value(value);
    else if (!strcmp(key, "cheat_credits"))
        opt_cheat_credits = bool_value(value);
    else if (!strcmp(key, "cheat_health"))
        opt_cheat_health = bool_value(value);
    else if (!strcmp(key, "cheat_onehit"))
        opt_cheat_onehit = bool_value(value);
    else if (!strcmp(key, "cheat_ammo"))
        opt_cheat_ammo = bool_value(value);
    else if (!strcmp(key, "cheat_special") || !strcmp(key, "cheat_special_gauge") ||
             !strcmp(key, "cheat_gauge") || !strcmp(key, "cheat_mp"))
        opt_cheat_special = bool_value(value);
    else if (!strcmp(key, "unlock_secrets"))
        opt_unlock_secrets = bool_value(value);
    else if (!strcmp(key, "saves_with_game"))
        opt_saves_with_game = bool_value(value);
    else if (!strcmp(key, "start_as"))
        snprintf(opt_start_as, sizeof(opt_start_as), "%s", value);
    else if (!strcmp(key, "cheat_status"))
        snprintf(opt_cheat_status, sizeof(opt_cheat_status), "%s", value);
    else if (!strcmp(key, "macros") || !strcmp(key, "macro_file") || !strcmp(key, "macros_file"))
        snprintf(opt_macros, sizeof(opt_macros), "%s", value);
    else if (!strcmp(key, "gameinfo_dir") || !strcmp(key, "game_info_dir"))
        snprintf(opt_gameinfo_dir, sizeof(opt_gameinfo_dir), "%s", value);
    else if (!strcmp(key, "macro_test"))
        opt_macro_test = bool_value(value);
    else if (!strcmp(key, "translation") || !strcmp(key, "translation_file"))
        snprintf(opt_translation, sizeof(opt_translation), "%s", value);
    else if (!strcmp(key, "dump_text") || !strcmp(key, "dump_text_file"))
        snprintf(opt_dump_text, sizeof(opt_dump_text), "%s", value);
    else if (!strcmp(key, "video_driver"))
        snprintf(opt_video_driver, sizeof(opt_video_driver), "%s", value);
    else if (!strcmp(key, "shader"))
        snprintf(opt_shader, sizeof(opt_shader), "%s", value);
    else if (!strcmp(key, "shader_preset"))
        snprintf(opt_shader_preset, sizeof(opt_shader_preset), "%s", value);
    else if (!strcmp(key, "scale_mode"))
        snprintf(opt_scale_mode, sizeof(opt_scale_mode), "%s", value);
    else if (!strcmp(key, "aspect"))
        snprintf(opt_aspect, sizeof(opt_aspect), "%s", value);
    else if (!strcmp(key, "shader_auto"))
        opt_shader_auto = bool_value(value);
    else if (!strcmp(key, "capture_dir"))
        snprintf(opt_capture_dir, sizeof(opt_capture_dir), "%s", value);
    else if (!strcmp(key, "auto_capture"))
        snprintf(opt_auto_capture, sizeof(opt_auto_capture), "%s", value);
    else if (!strcmp(key, "capture_play_seconds"))
    {
        int n = atoi(value);
        opt_capture_play_seconds = n > 0 ? n : 20;
    }
    else if (!strcmp(key, "capture_timeout"))
    {
        int n = atoi(value);
        opt_capture_timeout_set = 1;
        if (n > 0)
        {
            opt_capture_timeout = n;
            opt_capture_gameover_timeout = n;
        }
        else
        {
            opt_capture_timeout = 90;
            opt_capture_gameover_timeout = 30;
        }
    }
    else if (!strcmp(key, "explore_extra_seconds"))
    {
        int n = atoi(value);
        opt_explore_extra_seconds = n > 0 ? n : 0;
        gameplay_test_set_extra_seconds(opt_explore_extra_seconds);
    }
    else if (!strcmp(key, "capture_max_seconds"))
    {
        int n = atoi(value);
        opt_capture_max_seconds = n > 0 ? n : 180;
    }
    else if (!strcmp(key, "capture_force_gameover"))
        opt_capture_force_gameover = bool_value(value);
    else if (!strcmp(key, "capture_exit"))
        opt_capture_exit = bool_value(value);
    else if (!strcmp(key, "capture_shader"))
        opt_capture_shader = bool_value(value);
    else if (!strcmp(key, "ffmpeg"))
        snprintf(opt_ffmpeg, sizeof(opt_ffmpeg), "%s", value);
    else if (!strcmp(key, "auto_clip"))
    {
        int n = atoi(value);
        opt_auto_clip_seconds = n > 0 ? n : 0;
    }
    else if (!strcmp(key, "auto_clip_gameplay"))
        opt_auto_clip_gameplay = bool_value(value);
    else if (!strcmp(key, "record_shader"))
        opt_record_shader = bool_value(value);
    else if (!strcmp(key, "capture_mute"))
        opt_capture_mute = bool_value(value);
    else if (!strcmp(key, "capture_audio"))
        opt_capture_audio = bool_value(value);
    else if (!strcmp(key, "auto_legacy"))
        opt_auto_legacy = bool_value(value);
    else if (!strcmp(key, "detect_build"))
    {
        snprintf(opt_detect_path, sizeof(opt_detect_path), "%s", value);
        detect_mode = 1;
    }
    else if (!strcmp(key, "detect_build_batch"))
    {
        snprintf(opt_detect_path, sizeof(opt_detect_path), "%s", value);
        detect_batch_mode = 1;
    }
    else if (!strcmp(key, "detect_out"))
        snprintf(opt_detect_out, sizeof(opt_detect_out), "%s", value);
    else if (!strcmp(key, "gameplay_test"))
    {
        snprintf(opt_gameplay_test, sizeof(opt_gameplay_test), "%s", value);
    }
    else if (!strcmp(key, "gameplay_seconds"))
    {
        int n = atoi(value);
        opt_gameplay_seconds = n > 0 ? n : 60;
    }
    else if (!strcmp(key, "gameplay_exit"))
        opt_gameplay_exit = bool_value(value);
    else if (!strcmp(key, "config"))
        snprintf(opt_config, sizeof(opt_config), "%s", value);
    else
        return 0;
    return 1;
}

static void get_exe_dir(char *out, size_t size)
{
#ifdef _WIN32
    char path[1024];
    DWORD n = GetModuleFileNameA(NULL, path, (DWORD)sizeof(path));
    char *slash;
    if (n == 0 || n >= sizeof(path))
    {
        snprintf(out, size, ".");
        return;
    }
    slash = strrchr(path, '\\');
    if (!slash)
        slash = strrchr(path, '/');
    if (slash)
        *slash = 0;
    snprintf(out, size, "%s", path);
#else
    snprintf(out, size, ".");
#endif
}

static void set_ini_path(char *out, size_t size, const char *dir)
{
    const char *name = "romsetbor.ini";
    char sep = strchr(dir, '\\') ? '\\' : '/';
    size_t dlen = strlen(dir), nlen = strlen(name);
    if (size == 0)
        return;
    if (dlen + 1 + nlen >= size)
    {
        size_t keep = size - 1;
        if (keep > dlen)
            keep = dlen;
        memcpy(out, dir, keep);
        out[keep] = 0;
        return;
    }
    memcpy(out, dir, dlen);
    out[dlen] = sep;
    memcpy(out + dlen + 1, name, nlen + 1);
}

static void choose_config_path(int argc, char **argv, char *out, size_t size)
{
    const char *cfg = NULL, *dir = NULL;
    int i;
    for (i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--config") && i + 1 < argc)
            cfg = argv[++i];
        else if (!strcmp(argv[i], "--save-dir") && i + 1 < argc)
            dir = argv[++i];
    }
    if (size == 0)
        return;
    if (cfg && cfg[0])
    {
        snprintf(out, size, "%.*s", (int)(size - 1), cfg);
        return;
    }
    if (dir && dir[0])
    {
        set_ini_path(out, size, dir);
        return;
    }
    {
        char base[1024];
        get_exe_dir(base, sizeof(base));
        set_ini_path(out, size, base);
    }
}

#ifdef _WIN32
/* The system ANSI code page (not CP_ACP, which the manifest makes UTF-8). */
static UINT config_system_ansi_cp(void)
{
    wchar_t buf[16] = {0};
    UINT cp = 0;
    if (GetLocaleInfoW(GetSystemDefaultLCID(), LOCALE_IDEFAULTANSICODEPAGE, buf, 16) > 0)
        cp = (UINT)wcstoul(buf, NULL, 10);
    return cp ? cp : 1252;
}
#endif

/* Config lines are UTF-8.  romsetbor.ini files written by earlier builds hold
 * the system ANSI code page instead, so a line that is not valid UTF-8 is
 * decoded with that code page.  The result is written in the narrow encoding
 * the file APIs use (GetACP(): UTF-8 when the manifest is in effect). */
static void config_line_narrow(const char *raw, char *out, size_t cap)
{
#ifdef _WIN32
    wchar_t w[1100];
    if (cap == 0)
        return;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw, -1, w, 1100) <= 0 &&
        MultiByteToWideChar(config_system_ansi_cp(), 0, raw, -1, w, 1100) <= 0)
    {
        snprintf(out, cap, "%s", raw);
        return;
    }
    if (WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)cap, NULL, NULL) <= 0)
        snprintf(out, cap, "%s", raw);
#else
    snprintf(out, cap, "%s", raw);
#endif
}

static void load_config_file(const char *path)
{
    FILE *f;
    char raw[1024];
    char line[4096];
    unsigned lineno = 0;

    if (!path || !path[0])
        return;
    f = fopen(path, "rb");
    if (!f)
        return;
    while (fgets(raw, sizeof(raw), f))
    {
        char *s, *eq;
        char key[128];
        size_t ll = strlen(raw);
        lineno++;
        if (ll + 1 == sizeof(raw) && raw[ll - 1] != '\n')
        {
            /* longer than the buffer: skip the rest instead of parsing its tail */
            int ch;
            while ((ch = fgetc(f)) != EOF && ch != '\n')
                ;
            fprintf(stderr, "config: %s:%u: line too long, ignored\n", path, lineno);
            continue;
        }
        s = raw;
        if (lineno == 1 && (unsigned char)s[0] == 0xEF &&
            (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;
        config_line_narrow(s, line, sizeof(line));
        s = opt_trim(line);
        if (!*s || *s == '#' || *s == ';' || (s[0] == '/' && s[1] == '/'))
            continue;
        if (*s == '[')
            continue; /* [fartsbor] etc. */
        eq = strchr(s, '=');
        if (!eq)
            continue;
        *eq = 0;
        snprintf(key, sizeof(key), "%s", opt_trim(s));
        {
            char *value;
            char *c;
            /* '#' or ';' starts a comment only after whitespace, so a path such as
             * C:\games#2\rom or a value like key=#ff0000 stays intact. */
            for (c = eq + 1; *c; c++)
                if ((*c == '#' || *c == ';') && c > eq + 1 && isspace((unsigned char)c[-1]))
                {
                    *c = 0;
                    break;
                }
            value = opt_trim(eq + 1);
            if (!set_option(key, value))
                fprintf(stderr, "config: %s:%u: unknown option '%s'\n",
                        path, lineno, key);
        }
    }
    fclose(f);
    fprintf(stderr, "config: loaded %s\n", path);
}

static int key_held(SDL_Keycode kc)
{
    SDL_Scancode sc;
    if (kc == SDLK_UNKNOWN)
        return 0;
    sc = SDL_GetScancodeFromKey(kc);
    if (sc == SDL_SCANCODE_UNKNOWN)
        return 0;
    return SDL_GetKeyboardState(NULL)[sc] != 0;
}

static void parse_video_enums(void)
{
    char buf[64];
    size_t i;
    snprintf(buf, sizeof(buf), "%s", opt_scale_mode);
    for (i = 0; buf[i]; i++)
        buf[i] = (char)tolower((unsigned char)buf[i]);
    if (!strcmp(buf, "integer")) scale_mode_enum = GLV_SCALE_INTEGER;
    else if (!strcmp(buf, "stretch")) scale_mode_enum = GLV_SCALE_STRETCH;
    else scale_mode_enum = GLV_SCALE_FIT;

    snprintf(buf, sizeof(buf), "%s", opt_aspect);
    if (!strcmp(buf, "4:3")) aspect_mode_enum = GLV_ASPECT_4_3;
    else if (!strcmp(buf, "16:9")) aspect_mode_enum = GLV_ASPECT_16_9;
    else if (sscanf(buf, "%d:%d", &aspect_custom_w, &aspect_custom_h) == 2 &&
             aspect_custom_w > 0 && aspect_custom_h > 0)
        aspect_mode_enum = GLV_ASPECT_CUSTOM;
    else
        aspect_mode_enum = GLV_ASPECT_ORIGINAL;
}

static unsigned parse_capture_mask(const char *list)
{
    char buf[256];
    char *p;
    unsigned mask = 0;
    snprintf(buf, sizeof(buf), "%s", list ? list : "");
    p = buf;
    while (p && *p)
    {
        char *tok = p;
        char *next = strpbrk(p, ", ");
        if (next) *next++ = 0;
        p = next;
        while (*tok == ' ' || *tok == '\t') tok++;
        if (!*tok) continue;
        if (!strcmp(tok, "title")) mask |= 1u << CAP_STATE_TITLE;
        else if (!strcmp(tok, "select")) mask |= 1u << CAP_STATE_SELECT;
        else if (!strcmp(tok, "gameplay")) mask |= 1u << CAP_STATE_GAMEPLAY;
        else if (!strcmp(tok, "gameover") || !strcmp(tok, "game_over"))
            mask |= 1u << CAP_STATE_GAMEOVER;
        else if (!strcmp(tok, "stage")) mask |= 1u << CAP_STATE_STAGE;
    }
    return mask;
}

static int file_readable(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

static int find_in_path(const char *name, char *out, size_t size)
{
#ifdef _WIN32
    return SearchPathA(NULL, name, ".exe", (DWORD)size, out, NULL) != 0;
#else
    const char *env = getenv("PATH");
    const char *p = env;
    if (!env || !*env || size == 0)
        return 0;
    while (*p)
    {
        const char *end = strchr(p, ':');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len == 0)
            snprintf(out, size, "./%s", name);
        else
            snprintf(out, size, "%.*s/%s", (int)len, p, name);
        if (access(out, X_OK) == 0)
            return 1;
        if (!end)
            break;
        p = end + 1;
    }
    return 0;
#endif
}

static void resolve_ffmpeg(void)
{
    char base[1024], path[1200];
    char *b;
    if (opt_ffmpeg[0] && file_readable(opt_ffmpeg))
        return;
    if (opt_ffmpeg[0] && !strchr(opt_ffmpeg, '\\') && !strchr(opt_ffmpeg, '/'))
    {
        char found[1024];
        if (find_in_path(opt_ffmpeg, found, sizeof(found)))
        {
            snprintf(opt_ffmpeg, sizeof(opt_ffmpeg), "%s", found);
            return;
        }
    }
    if (file_readable("tools/ffmpeg/ffmpeg.exe"))
    {
        snprintf(opt_ffmpeg, sizeof(opt_ffmpeg), "%s", "tools/ffmpeg/ffmpeg.exe");
        return;
    }
    b = SDL_GetBasePath();
    base[0] = 0;
    if (b)
    {
        snprintf(base, sizeof(base), "%s", b);
        SDL_free(b);
    }
    if (base[0])
    {
        snprintf(path, sizeof(path), "%stools%cffmpeg%cffmpeg.exe", base,
                 strchr(base, '\\') ? '\\' : '/', strchr(base, '\\') ? '\\' : '/');
        if (file_readable(path))
        {
            snprintf(opt_ffmpeg, sizeof(opt_ffmpeg), "%.*s",
                     (int)(sizeof(opt_ffmpeg) - 1), path);
            return;
        }
    }
    if (find_in_path("ffmpeg", path, sizeof(path)))
        snprintf(opt_ffmpeg, sizeof(opt_ffmpeg), "%.*s",
                 (int)(sizeof(opt_ffmpeg) - 1), path);
}

/* ----------------------------------------------------------------- main */

#ifdef _WIN32
/* WC_NO_BEST_FIT_CHARS and lpDefaultChar/lpUsedDefaultChar are rejected
 * (ERROR_INVALID_FLAGS / ERROR_INVALID_PARAMETER) when the ANSI code page is
 * UTF-8, which CP_ACP then resolves to.  UTF-8 never has unmappable
 * characters, so the best-fit check is skipped in that case. */
static int wide_to_acp(const wchar_t *w, char *out, int cap, BOOL *used_default)
{
    if (GetACP() == CP_UTF8)
        return WideCharToMultiByte(CP_ACP, 0, w, -1, out, cap, NULL, NULL);
    return WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w, -1, out, cap,
                               NULL, used_default);
}

/* Recover the real Unicode command line on Windows.  The MinGW C runtime
 * converts argv through the active ANSI code page, which turns characters
 * outside it (for example U+00B4 in a game name on a Greek/CP1253 system)
 * into a different byte or a path separator.  Convert representable args
 * through the ANSI code page as before, and use the 8.3 short path for
 * existing non-ANSI paths so the narrow file APIs used by the engines and
 * core still reach the right file. */
static char *win_argv_narrow_one(const wchar_t *w)
{
    int need;
    BOOL used_default = FALSE;
    char *out;
    need = wide_to_acp(w, NULL, 0, &used_default);
    if (need > 0 && !used_default)
    {
        out = (char *)malloc((size_t)need);
        if (out && wide_to_acp(w, out, need, NULL) > 0)
            return out;
        free(out);
    }
    {
        DWORD n = GetShortPathNameW(w, NULL, 0);
        if (n > 0)
        {
            wchar_t *sw = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
            if (sw && GetShortPathNameW(w, sw, n) > 0)
            {
                need = WideCharToMultiByte(CP_ACP, 0, sw, -1, NULL, 0, NULL, NULL);
                if (need > 0)
                {
                    out = (char *)malloc((size_t)need);
                    if (out &&
                        WideCharToMultiByte(CP_ACP, 0, sw, -1, out, need, NULL, NULL) > 0)
                    {
                        free(sw);
                        return out;
                    }
                    free(out);
                }
            }
            free(sw);
        }
    }
    need = WideCharToMultiByte(CP_ACP, 0, w, -1, NULL, 0, NULL, NULL);
    if (need <= 0)
        return NULL;
    out = (char *)malloc((size_t)need);
    if (!out)
        return NULL;
    if (WideCharToMultiByte(CP_ACP, 0, w, -1, out, need, NULL, NULL) <= 0)
    {
        free(out);
        return NULL;
    }
    return out;
}

static int win_argv_narrow(int *argc_out, char ***argv_out)
{
    const wchar_t *cmd = GetCommandLineW();
    const wchar_t *p;
    wchar_t **wv;
    char **av;
    int cap = 64, argc = 0, i;

    if (!cmd)
        return 0;
    wv = (wchar_t **)malloc((size_t)cap * sizeof(wchar_t *));
    if (!wv)
        return 0;
    p = cmd;
    while (*p)
    {
        size_t len = 0;
        int quoted = 0;
        wchar_t *buf;
        while (*p == L' ' || *p == L'\t')
            p++;
        if (!*p)
            break;
        buf = (wchar_t *)malloc((wcslen(p) + 1) * sizeof(wchar_t));
        if (!buf)
            break;
        while (*p)
        {
            if (!quoted && (*p == L' ' || *p == L'\t'))
                break;
            if (*p == L'\\')
            {
                int bs = 0;
                const wchar_t *q = p;
                while (*q == L'\\')
                {
                    bs++;
                    q++;
                }
                if (*q == L'"')
                {
                    int k;
                    for (k = 0; k < bs / 2; k++)
                        buf[len++] = L'\\';
                    if ((bs & 1) == 0)
                    {
                        quoted = !quoted;
                        q++;
                    }
                    else
                    {
                        buf[len++] = L'"';
                        q++;
                    }
                    p = q;
                    continue;
                }
                for (i = 0; i < bs; i++)
                    buf[len++] = L'\\';
                p = q;
                continue;
            }
            if (*p == L'"')
            {
                quoted = !quoted;
                p++;
                continue;
            }
            buf[len++] = *p++;
        }
        buf[len] = 0;
        if (argc == cap)
        {
            wchar_t **nw;
            cap *= 2;
            nw = (wchar_t **)realloc(wv, (size_t)cap * sizeof(wchar_t *));
            if (!nw)
            {
                free(buf);
                break;
            }
            wv = nw;
        }
        wv[argc++] = buf;
    }
    av = (char **)calloc((size_t)argc + 1, sizeof(char *));
    if (!av)
    {
        for (i = 0; i < argc; i++)
            free(wv[i]);
        free(wv);
        return 0;
    }
    for (i = 0; i < argc; i++)
    {
        /* --start-as names a model, not a file path: keep the UTF-8 bytes
         * that --list-characters / the picker produce (paths still use the
         * ANSI/short-path conversion below). */
        if (i > 0 && !wcscmp(wv[i - 1], L"--start-as") && wv[i][0])
        {
            int need = WideCharToMultiByte(CP_UTF8, 0, wv[i], -1, NULL, 0, NULL, NULL);
            if (need > 0)
            {
                av[i] = (char *)malloc((size_t)need);
                if (av[i] &&
                    WideCharToMultiByte(CP_UTF8, 0, wv[i], -1, av[i], need, NULL, NULL) > 0)
                {
                    free(wv[i]);
                    continue;
                }
                free(av[i]);
                av[i] = NULL;
            }
        }
        av[i] = win_argv_narrow_one(wv[i]);
        if (!av[i])
            av[i] = _strdup("");
        free(wv[i]);
    }
    free(wv);
    *argc_out = argc;
    *argv_out = av;
    return 1;
}

/* The Windows executable uses the GUI subsystem so starting a game from a
 * launcher never opens a black console window.  For command-line use from a
 * terminal, attach to the parent console and bind only the streams that do
 * not already have an inherited handle (redirected pipes/files keep theirs). */
static int win_std_handle_usable(DWORD id)
{
    HANDLE h = GetStdHandle(id);
    if (!h || h == INVALID_HANDLE_VALUE)
        return 0;
    return GetFileType(h) != FILE_TYPE_UNKNOWN;
}

static void win_console_attach_for_cli(void)
{
    int out_ok = win_std_handle_usable(STD_OUTPUT_HANDLE);
    int err_ok = win_std_handle_usable(STD_ERROR_HANDLE);
    int in_ok = win_std_handle_usable(STD_INPUT_HANDLE);
    if (out_ok && err_ok)
        return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    if (!out_ok)
        (void)freopen("CONOUT$", "w", stdout);
    if (!err_ok)
        (void)freopen("CONOUT$", "w", stderr);
    if (!in_ok)
        (void)freopen("CONIN$", "r", stdin);
}
#endif

static void usage(const char *argv0)
{
    fprintf(stderr,
            "RomsetBOR " ROMSETBOR_VERSION " (OpenBOR multi-engine) standalone - based on OpenBOR\n\n"
            "usage: %s [options] <game.pak | game-folder | game.zip>\n\n"
            "  --engine <name>   auto (default) or a version of --list-engines\n"
            "  --list-engines    print the engine versions built in\n"
            "  --no-known-games  engine auto: skip the known-game table, only detect\n"
            "  --save-state-question <ask|always|never>\n"
            "                    engine auto: what to do when only another engine can save states\n"
            "  --list-pads       print connected pads as JSON and exit\n"
            "  --pad-test        live input diagnostics window (Esc exits)\n"
            "  --config <file>   load romsetbor.ini (default: next to the exe or save dir)\n"
            "  --controls <file> controller mapping file\n"
            "                    (default: <save dir>/romsetbor_controls.ini)\n"
            "  --allow-cheats    ignore a mod's nocheats setting and expose cheats\n"
            "  --skip-intro      skip startup logo and intro scene(s)\n"
            "  --auto-start      press Start through title screens to the main menu\n"
            "  --fast-forward-key <key>  hold/toggle key for fast-forward (default Tab)\n"
            "  --fast-forward-speed <2|4|8>  fast-forward multiplier (default 4)\n"
            "  --fast-forward-toggle  fast-forward toggles instead of holding\n"
            "  --fast-forward-allow-automation  allow FF in capture/gameplay-test/netplay/attract/replay\n"
            "  --netplay | --attract | --replay  non-interactive mode guards (diagnostic)\n"
            "  --ff-speed <2-8>  alias for --fast-forward-speed\n"
            "  --ff-toggle       alias for --fast-forward-toggle\n"
            "  --quick-exit      quick-exit key/combo saves settings and closes\n"
            "  --quick-exit-key <key>  quick-exit key (default Esc)\n"
            "  --rewind          enable rewind history (default off)\n"
            "  --rewind-key <key>  hold to rewind (default Backspace)\n"
            "  --state-slot <1-10>  active save-state slot (default 1)\n"
            "  --skip-outro      skip the quit/credits outro\n"
            "  --skip-endings    skip end-of-game completion and credits scenes\n"
            "  --check-updates-at-startup  check GitHub metadata once at startup\n"
            "  --check-updates   check latest release, print JSON (no download)\n"
            "  --install-update  verify/download/stage update for the helper swap\n"
            "  --rollback-update restore the newest backups\\updates backup\n"
            "  --studio-launch   hide/disable self-update (also ROMSET_STUDIO_LAUNCH=1)\n"
            "  --update-menu-dump  print self-update menu state and exit\n"
            "  --cheat-lives     keep lives at their maximum\n"
            "  --cheat-credits   keep credits at their maximum\n"
            "  --cheat-health    keep player health at maximum\n"
            "  --cheat-onehit    enemies die on the first hit\n"
            "  --cheat-ammo      player weapons never run out of ammo\n"
            "  --cheat-special   player special/MP gauge stays full\n"
            "  --unlock-secrets  make secret/hidden playable characters selectable\n"
            "                    (LNS games, and games that lock characters by clear count:\n"
            "                    also raises that count in the game's .sav, keeping a .sav.bak)\n"
            "  --saves-with-game keep per-game saves, scores, settings and states next\n"
            "                    to a loose .pak (default off; loose paks only)\n"
            "  --start-as <name> skip the select screen and start P1 as this model\n"
            "  --cheat-status <file>  append JSON cheat/state lines for tests\n"
            "  --macros <file>   load a move-macro JSON file instead of <game>.macros.json\n"
            "  --macro-test      log macro inputs and specials as ROMBOR_MACRO_JSON\n"
            "  --list-characters <pak|dir|zip>  print playable characters as JSON\n"
            "  --translation <file>  load a UTF-8 translation table\n"
            "  --dump-text <file>    record distinct displayed strings\n"
            "  --video-driver sdl|gl|auto  renderer (default auto)\n"
            "  --shader <path.glslp>     load a specific GLSL preset\n"
            "  --shader-preset <name>    load shaders/<name>.glslp\n"
            "  --shader-auto             pick a preset from the game resolution\n"
            "  --scale-mode integer|fit|stretch  GL presentation mode (default fit)\n"
            "  --aspect original|4:3|16:9|W:H    GL aspect (default original)\n"
            "  --render-preview <in.png> <preset> <out.png> [W H]\n"
            "                           run a preset offline and save a PNG\n"
            "  --capture-dir <dir>       PNG/screenshot output directory\n"
            "  --auto-capture <states>   title,select,gameplay,gameover,stage\n"
            "  --capture-play-seconds <n> auto-play time for gameplay (default 20)\n"
            "  --capture-timeout <sec>   explicit total auto-capture timeout\n"
            "  --capture-max-seconds <n> hard cap for auto-play/capture (default 180)\n"
            "  --explore-extra-seconds <n> extra time for the test player once it has\n"
            "                            to search for the fight (default 0)\n"
            "  --capture-force-gameover  force game over once gameplay is captured\n"
            "  --capture-exit            exit after auto-capture/auto-clip\n"
            "  --capture-shader          capture post-shader output where possible\n"
            "  --capture-mute on|off     mute speakers during the capture (default on)\n"
            "  --capture-audio on|off    put game audio in the clip (default on)\n"
            "  --gameplay-test <json>    run the 60 s gameplay test and write the result\n"
            "  --gameplay-seconds <n>    gameplay test length (default 60)\n"
            "  --gameplay-exit           exit when the gameplay test finishes\n"
            "  --gameplay-stop-after-fight <sec>  finish early once a real fight has\n"
            "                            lasted this many seconds total (0 = at once)\n"
            "  --ffmpeg <path>           ffmpeg executable for F9/auto-clip\n"
            "  --auto-clip <seconds>     record a clip automatically\n"
            "  --auto-clip-gameplay      start the auto-clip in gameplay\n"
            "  --record-shader           record post-shader output\n"
            "  --extract-assets <pak|dir|zip> <outdir>  export images + assets.json\n"
            "  --extract-info <pak|dir> --out <dir> [--data-dir <dir>] [--force]\n"
            "                    write <cache_key>.info.json (user.json is read-only)\n"
            "  --extract-info-all --library <OpenBor root> --out <dir> [--force]\n"
            "                    extract every root .pak; JSON progress lines on stdout\n"
            "  --stats-csv <file> optional per-game summary CSV for --extract-info*\n"
            "  --gameinfo-dir <dir> gameinfo directory for the F1 Move list / macro labels\n"
            "  --detect-build <pak|dir|zip>  analyse every engine's vocabulary, print JSON\n"
            "  --detect-build-batch <dir> <out.json>  scan paks, folders and zips\n"
            "  --auto-legacy             engine auto: oldest on a tie (old behaviour)\n"
            "  --fullscreen      start in fullscreen (F11 / Alt+Enter toggle)\n"
            "  --scale <n>       window size: n x the game's resolution (default 2)\n"
            "  --gamma <n>       OpenBOR gamma, -255 ... 255 (default 0)\n"
            "  --no-analog       the left stick does not move like the D-pad\n"
            "  --no-rumble       no controller rumble\n"
            "  --save-dir <dir>  where OpenBOR/ is written (default: next to the program)\n"
            "  --licenses        print the embedded licence/notice text and exit\n\n"
            "All options above except the run modes (--list-*, --pad-test) can also be\n"
            "set as keys in romsetbor.ini (hyphens or underscores accepted).\n\n"
            "keys: arrows, Z X A S Q W, Enter = Start, Right Shift = Select, Esc = quit\n"
            "      F1 = options/move list (pauses), F2 = input strip\n"
            "      F5 = save state, F6 = next state slot, F7 = load state\n"
            "      hold Tab = fast-forward (--fast-forward-key; F1 selects 2x/4x/8x)\n"
            "      hold Backspace = rewind (when --rewind/F1 option is on)\n",
            argv0);
}

static void default_save_dir(void)
{
    char *base = SDL_GetBasePath();

    if (base)
    {
        size_t n;
        snprintf(save_dir, sizeof(save_dir), "%s", base);
        SDL_free(base);
        n = strlen(save_dir);
        /* no trailing separator: the core appends "/OpenBOR/" */
        while (n > 1 && (save_dir[n - 1] == '/' || save_dir[n - 1] == '\\'))
            save_dir[--n] = 0;
    }
    else
        strcpy(save_dir, ".");
}

static void print_json_string(FILE *f, const char *s)
{
    ob_json_write(f, s, OB_JSON_NRT | OB_JSON_BF);
}

/* the engine names from the core's option (set_environment declares them) */
static int valid_engine(const char *name)
{
    char buf[sizeof(engine_values)], *tok;

    snprintf(buf, sizeof(buf), "%s", engine_values);
    for (tok = strtok(buf, "|"); tok; tok = strtok(NULL, "|"))
        if (!strcmp(tok, name))
            return 1;
    return 0;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    win_console_attach_for_cli();
    {
        int wargc = 0;
        char **wargv = NULL;
        if (win_argv_narrow(&wargc, &wargv) && wargc > 0)
        {
            argc = wargc;
            argv = wargv;
        }
    }
#endif
    const char *pak = NULL;
    struct retro_game_info game;
    struct retro_system_av_info av;
    Uint64 freq, next;
    int i, list = 0, list_pads = 0, pad_test = 0;
    int savedir_given;
    int update_check_mode = 0, update_install_mode = 0, update_rollback_mode = 0;
    int update_menu_dump_mode = 0;
    int save_check_startup_mode = 0, save_check_startup_value = 0;
    long frame_no = 0;

    fb_trace_init(NULL);
    fb_trace_install_crash_handlers();
    fb_trace("=== RomsetBOR %s (OpenBOR multi-engine) start: argc=%d argv0=%s ===",
             ROMSETBOR_VERSION, argc, argc > 0 && argv[0] ? argv[0] : "-");
    fb_trace("argument parse: begin");

    {
        char config_path[1024];
        choose_config_path(argc, argv, config_path, sizeof(config_path));
        if (config_path[0])
        {
            snprintf(opt_config, sizeof(opt_config), "%s", config_path);
            load_config_file(config_path);
        }
    }

    for (i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--engine") && i + 1 < argc)
            set_option("engine", argv[++i]);
        else if (!strcmp(argv[i], "--list-engines"))
            list = 1;
        else if (!strcmp(argv[i], "--save-state-question") && i + 1 < argc)
            set_option("save_state_question", argv[++i]);
        else if (!strcmp(argv[i], "--no-known-games"))
            set_option("no_known_games", "on");
        else if (!strcmp(argv[i], "--list-pads"))
            list_pads = 1;
        else if (!strcmp(argv[i], "--pad-test"))
            pad_test = 1;
        else if (!strcmp(argv[i], "--config") && i + 1 < argc)
            i++; /* loaded before the CLI pass */
        else if (!strcmp(argv[i], "--controls") && i + 1 < argc)
            set_option("controls", argv[++i]);
        else if (!strcmp(argv[i], "--allow-cheats"))
            set_option("allow_cheats", "on");
        else if (!strcmp(argv[i], "--skip-intro"))
            set_option("skip_intro", "on");
        else if (!strcmp(argv[i], "--auto-start"))
            set_option("auto_start", "on");
        else if ((!strcmp(argv[i], "--fast-forward-key") ||
                  !strcmp(argv[i], "--ff-key")) && i + 1 < argc)
            set_option("fast_forward_key", argv[++i]);
        else if ((!strcmp(argv[i], "--fast-forward-speed") ||
                  !strcmp(argv[i], "--ff-speed")) && i + 1 < argc)
            set_option("ff_speed", argv[++i]);
        else if (!strcmp(argv[i], "--fast-forward-toggle") ||
                 !strcmp(argv[i], "--ff-toggle"))
            set_option("ff_toggle", "on");
        else if (!strcmp(argv[i], "--fast-forward-allow-automation") ||
                 !strcmp(argv[i], "--ff-allow-automation") ||
                 !strcmp(argv[i], "--allow-fast-forward"))
            set_option("fast_forward_allow_automation", "on");
        else if (!strcmp(argv[i], "--netplay"))
            set_option("netplay", "on");
        else if (!strcmp(argv[i], "--attract"))
            set_option("attract", "on");
        else if (!strcmp(argv[i], "--replay"))
            set_option("replay", "on");
        else if (!strcmp(argv[i], "--quick-exit"))
            set_option("quick_exit", "on");
        else if (!strcmp(argv[i], "--quick-exit-key") && i + 1 < argc)
            set_option("quick_exit_key", argv[++i]);
        else if (!strcmp(argv[i], "--rewind"))
            set_option("rewind", "on");
        else if (!strcmp(argv[i], "--rewind-key") && i + 1 < argc)
            set_option("rewind_key", argv[++i]);
        else if (!strcmp(argv[i], "--state-slot") && i + 1 < argc)
            set_option("state_slot", argv[++i]);
        else if (!strcmp(argv[i], "--skip-outro"))
            set_option("skip_outro", "on");
        else if (!strcmp(argv[i], "--skip-endings"))
            set_option("skip_endings", "on");
        else if (!strcmp(argv[i], "--check-updates-at-startup"))
            set_option("check_updates_at_startup", "on");
        else if (!strcmp(argv[i], "--check-updates") || !strcmp(argv[i], "--update-check"))
            update_check_mode = 1;
        else if (!strcmp(argv[i], "--install-update") || !strcmp(argv[i], "--update-install"))
            update_install_mode = 1;
        else if (!strcmp(argv[i], "--rollback-update") || !strcmp(argv[i], "--update-rollback"))
            update_rollback_mode = 1;
        else if (!strcmp(argv[i], "--update-menu-dump"))
            update_menu_dump_mode = 1;
        else if (!strcmp(argv[i], "--studio-launch"))
            su_set_studio_launch(1);
        else if (!strcmp(argv[i], "--save-check-at-startup") && i + 1 < argc)
        {
            save_check_startup_value = bool_value(argv[++i]);
            save_check_startup_mode = 1;
        }
        else if (!strcmp(argv[i], "--cheat-lives"))
            set_option("cheat_lives", "on");
        else if (!strcmp(argv[i], "--cheat-credits"))
            set_option("cheat_credits", "on");
        else if (!strcmp(argv[i], "--cheat-health"))
            set_option("cheat_health", "on");
        else if (!strcmp(argv[i], "--cheat-onehit"))
            set_option("cheat_onehit", "on");
        else if (!strcmp(argv[i], "--cheat-ammo"))
            set_option("cheat_ammo", "on");
        else if (!strcmp(argv[i], "--cheat-special") || !strcmp(argv[i], "--cheat-gauge"))
            set_option("cheat_special", "on");
        else if (!strcmp(argv[i], "--unlock-secrets"))
            set_option("unlock_secrets", "on");
        else if (!strcmp(argv[i], "--no-unlock-secrets"))
            set_option("unlock_secrets", "off");
        else if (!strcmp(argv[i], "--no-start-as"))
            set_option("start_as", "");
        else if (!strcmp(argv[i], "--saves-with-game"))
            set_option("saves_with_game", "on");
        else if (!strcmp(argv[i], "--start-as") && i + 1 < argc)
            set_option("start_as", argv[++i]);
        else if (!strcmp(argv[i], "--cheat-status") && i + 1 < argc)
            set_option("cheat_status", argv[++i]);
        else if (!strcmp(argv[i], "--macros") && i + 1 < argc)
            set_option("macros", argv[++i]);
        else if (!strcmp(argv[i], "--macro-test"))
            set_option("macro_test", "on");
        else if (!strcmp(argv[i], "--list-characters") && i + 1 < argc)
        {
            snprintf(opt_list_chars_path, sizeof(opt_list_chars_path), "%s", argv[++i]);
            list_chars_mode = 1;
        }
        else if (!strcmp(argv[i], "--translation") && i + 1 < argc)
            set_option("translation", argv[++i]);
        else if (!strcmp(argv[i], "--dump-text") && i + 1 < argc)
            set_option("dump_text", argv[++i]);
        else if (!strcmp(argv[i], "--video-driver") && i + 1 < argc)
            set_option("video_driver", argv[++i]);
        else if (!strcmp(argv[i], "--shader") && i + 1 < argc)
            set_option("shader", argv[++i]);
        else if (!strcmp(argv[i], "--shader-preset") && i + 1 < argc)
            set_option("shader_preset", argv[++i]);
        else if (!strcmp(argv[i], "--shader-auto"))
            set_option("shader_auto", "on");
        else if (!strcmp(argv[i], "--scale-mode") && i + 1 < argc)
            set_option("scale_mode", argv[++i]);
        else if (!strcmp(argv[i], "--aspect") && i + 1 < argc)
            set_option("aspect", argv[++i]);
        else if (!strcmp(argv[i], "--render-preview") && i + 3 < argc)
        {
            snprintf(opt_preview_in, sizeof(opt_preview_in), "%s", argv[++i]);
            snprintf(opt_preview_preset, sizeof(opt_preview_preset), "%s", argv[++i]);
            snprintf(opt_preview_out, sizeof(opt_preview_out), "%s", argv[++i]);
            if (i + 2 < argc && isdigit((unsigned char)argv[i + 1][0]) &&
                isdigit((unsigned char)argv[i + 2][0]))
            {
                opt_preview_w = atoi(argv[++i]);
                opt_preview_h = atoi(argv[++i]);
            }
            preview_mode = 1;
        }
        else if (!strcmp(argv[i], "--capture-dir") && i + 1 < argc)
            set_option("capture_dir", argv[++i]);
        else if (!strcmp(argv[i], "--auto-capture") && i + 1 < argc)
            set_option("auto_capture", argv[++i]);
        else if (!strcmp(argv[i], "--capture-play-seconds") && i + 1 < argc)
            set_option("capture_play_seconds", argv[++i]);
        else if (!strcmp(argv[i], "--capture-timeout") && i + 1 < argc)
            set_option("capture_timeout", argv[++i]);
        else if (!strcmp(argv[i], "--explore-extra-seconds") && i + 1 < argc)
            set_option("explore_extra_seconds", argv[++i]);
        else if (!strcmp(argv[i], "--capture-max-seconds") && i + 1 < argc)
            set_option("capture_max_seconds", argv[++i]);
        else if (!strcmp(argv[i], "--capture-force-gameover"))
            set_option("capture_force_gameover", "on");
        else if (!strcmp(argv[i], "--capture-exit"))
            set_option("capture_exit", "on");
        else if (!strcmp(argv[i], "--capture-shader"))
            set_option("capture_shader", "on");
        else if (!strcmp(argv[i], "--gameplay-test") && i + 1 < argc)
            set_option("gameplay_test", argv[++i]);
        else if (!strcmp(argv[i], "--gameplay-seconds") && i + 1 < argc)
            set_option("gameplay_seconds", argv[++i]);
        else if (!strcmp(argv[i], "--gameplay-exit"))
            set_option("gameplay_exit", "on");
        else if (!strcmp(argv[i], "--gameplay-stop-after-fight") && i + 1 < argc)
        {
            opt_gameplay_stop_after_fight = atoi(argv[++i]);
            if (opt_gameplay_stop_after_fight < 0)
                opt_gameplay_stop_after_fight = 0;
        }
        else if (!strcmp(argv[i], "--ffmpeg") && i + 1 < argc)
            set_option("ffmpeg", argv[++i]);
        else if (!strcmp(argv[i], "--auto-clip") && i + 1 < argc)
            set_option("auto_clip", argv[++i]);
        else if (!strcmp(argv[i], "--auto-clip-gameplay"))
            set_option("auto_clip_gameplay", "on");
        else if (!strcmp(argv[i], "--record-shader"))
            set_option("record_shader", "on");
        else if (!strcmp(argv[i], "--capture-mute") && i + 1 < argc)
            set_option("capture_mute", argv[++i]);
        else if (!strcmp(argv[i], "--capture-audio") && i + 1 < argc)
            set_option("capture_audio", argv[++i]);
        else if (!strcmp(argv[i], "--extract-assets") && i + 2 < argc)
        {
            snprintf(opt_extract_src, sizeof(opt_extract_src), "%s", argv[++i]);
            snprintf(opt_extract_out, sizeof(opt_extract_out), "%s", argv[++i]);
            extract_mode = 1;
        }
        else if (!strcmp(argv[i], "--extract-info") && i + 1 < argc)
        {
            snprintf(opt_gameinfo_src, sizeof(opt_gameinfo_src), "%s", argv[++i]);
            gameinfo_mode = 1;
        }
        else if (!strcmp(argv[i], "--extract-info-all"))
        {
            gameinfo_mode = 2;
        }
        else if (!strcmp(argv[i], "--library") && i + 1 < argc)
        {
            snprintf(opt_gameinfo_library, sizeof(opt_gameinfo_library), "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--out") && i + 1 < argc)
        {
            snprintf(opt_gameinfo_out, sizeof(opt_gameinfo_out), "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--data-dir") && i + 1 < argc)
        {
            snprintf(opt_gameinfo_data, sizeof(opt_gameinfo_data), "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--stats-csv") && i + 1 < argc)
        {
            snprintf(opt_gameinfo_stats, sizeof(opt_gameinfo_stats), "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--gameinfo-dir") && i + 1 < argc)
        {
            snprintf(opt_gameinfo_dir, sizeof(opt_gameinfo_dir), "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--force"))
        {
            opt_gameinfo_force = 1;
        }
        else if (!strcmp(argv[i], "--detect-build") && i + 1 < argc)
        {
            snprintf(opt_detect_path, sizeof(opt_detect_path), "%s", argv[++i]);
            detect_mode = 1;
        }
        else if (!strcmp(argv[i], "--detect-build-batch") && i + 2 < argc)
        {
            snprintf(opt_detect_path, sizeof(opt_detect_path), "%s", argv[++i]);
            snprintf(opt_detect_out, sizeof(opt_detect_out), "%s", argv[++i]);
            detect_batch_mode = 1;
        }
        else if (!strcmp(argv[i], "--auto-legacy"))
            set_option("auto_legacy", "on");
        else if (!strcmp(argv[i], "--fullscreen"))
            set_option("fullscreen", "on");
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            set_option("scale", argv[++i]);
        else if (!strcmp(argv[i], "--gamma") && i + 1 < argc)
            set_option("gamma", argv[++i]);
        else if (!strcmp(argv[i], "--no-analog"))
            set_option("analog", "off");
        else if (!strcmp(argv[i], "--no-rumble"))
            set_option("rumble", "off");
        else if (!strcmp(argv[i], "--save-dir") && i + 1 < argc)
            set_option("save_dir", argv[++i]);
        else if (!strcmp(argv[i], "--version") || !strcmp(argv[i], "-v")) {
            printf("RomsetBOR %s - based on OpenBOR\n", ROMSETBOR_VERSION);
            return 0;
        }
        else if (!strcmp(argv[i], "--licenses")) {
            licenses_mode = 1;
        }
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help"))
        {
            usage(argv[0]);
            return 0;
        }
        else if (argv[i][0] == '-' && argv[i][1])
        {
            fprintf(stderr, "unknown option %s\n\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
        else
        {
            pak = argv[i];
            snprintf(game_arg_path, sizeof(game_arg_path), "%s", argv[i]);
        }
    }

    g_argc = argc;
    g_argv = argv;
    get_exe_dir(update_exe_dir, sizeof(update_exe_dir));
    {
        char list_file[sizeof(update_exe_dir) + 32];
        char db_file[sizeof(update_exe_dir) + 40];
#ifdef _WIN32
        snprintf(list_file, sizeof(list_file), "%s/known_games.txt", update_exe_dir);
        snprintf(db_file, sizeof(db_file), "%s/romsetbor_gamedb.txt", update_exe_dir);
#else
        /* get_exe_dir() is the current folder outside Windows */
        char *base = SDL_GetBasePath();     /* ends with a separator */
        snprintf(list_file, sizeof(list_file), "%sknown_games.txt", base ? base : "./");
        snprintf(db_file, sizeof(db_file), "%sromsetbor_gamedb.txt", base ? base : "./");
        SDL_free(base);
#endif
        kg_configure(opt_known_games, list_file);
        gdb_configure(opt_known_games, db_file);
    }

    if (licenses_mode)
    {
        const char *lic = fb_licenses_text();
#ifdef _WIN32
        _setmode(_fileno(stdout), _O_BINARY);
#endif
        fwrite(lic, 1, strlen(lic), stdout);
        return 0;
    }
    if (save_check_startup_mode)
    {
        int ok = su_save_config_option(opt_config, "check_updates_at_startup",
                                       save_check_startup_value);
        if (!ok)
        {
            fprintf(stderr, "self-update: could not save check_updates_at_startup to '%s'\n",
                    opt_config);
            return 1;
        }
        printf("saved check_updates_at_startup=%s to %s\n",
               save_check_startup_value ? "on" : "off", opt_config);
        return 0;
    }
    if (update_menu_dump_mode)
    {
        if (!ROMSETBOR_SELF_UPDATE || su_is_studio_launch())
            printf("UPDATES_DISABLED\n");
        else
        {
            printf("Check for updates\n");
            printf("Check at startup: %s\n",
                   opt_check_updates_at_startup ? "ON" : "OFF");
            printf("Rollback last update\n");
        }
        return 0;
    }
    if (update_check_mode)
    {
        SuCheck chk;
        if (!su_check_update(su_installed_version(), &chk))
        {
            fprintf(stderr, "self-update: %s\n", chk.error);
            fb_trace("self-update: check FAILED: %s", chk.error);
            return strstr(chk.error, "disabled") ? 4 : 2;
        }
        printf("{\"installed\":");
        print_json_string(stdout, chk.installed);
        printf(",\"latest\":");
        print_json_string(stdout, chk.latest);
        printf(",\"tag\":");
        print_json_string(stdout, chk.release.tag);
        printf(",\"name\":");
        print_json_string(stdout, chk.release.name);
        printf(",\"asset\":");
        print_json_string(stdout, chk.asset_name);
        printf(",\"update_available\":%s,\"notes\":",
               chk.update_available ? "true" : "false");
        print_json_string(stdout, chk.release.notes);
        printf(",\"notes_present\":%s,\"html_url\":",
               chk.release.notes[0] ? "true" : "false");
        print_json_string(stdout, chk.release.html_url);
        printf("}\n");
        fflush(stdout);
        fb_trace("self-update: check installed='%s' latest='%s' update=%d",
                 chk.installed, chk.latest, chk.update_available);
        return 0;
    }
    if (update_install_mode)
    {
        SuCheck chk;
        char err[512] = "";
        if (!su_check_update(su_installed_version(), &chk))
        {
            fprintf(stderr, "self-update: %s\n", chk.error);
            fb_trace("self-update: install check FAILED: %s", chk.error);
            return strstr(chk.error, "disabled") ? 4 : 2;
        }
        if (!chk.update_available)
        {
            fprintf(stderr, "self-update: already up to date (installed %s, latest %s)\n",
                    chk.installed, chk.latest);
            return 3;
        }
        if (!su_install_update(&chk, update_exe_dir, 0, argc, argv, err, sizeof(err)))
        {
            fprintf(stderr, "self-update: %s\n", err[0] ? err : "install failed");
            fb_trace("self-update: install FAILED: %s", err);
            return 2;
        }
        printf("update staged (%s); romsetbor-updater started\n", chk.latest);
        fflush(stdout);
        fb_trace("self-update: staged %s; exiting for helper swap", chk.latest);
        return 0;
    }
    if (update_rollback_mode)
    {
        char err[512] = "";
        if (!su_rollback_update(update_exe_dir, 0, argc, argv, err, sizeof(err)))
        {
            fprintf(stderr, "self-update: %s\n", err[0] ? err : "rollback failed");
            fb_trace("self-update: rollback FAILED: %s", err);
            return strstr(err, "disabled") ? 4 : 2;
        }
        printf("rollback scheduled; romsetbor-updater started\n");
        fflush(stdout);
        fb_trace("self-update: rollback scheduled; exiting for helper restore");
        return 0;
    }

    savedir_given = save_dir[0] != 0;
    capture_request_mask = parse_capture_mask(opt_auto_capture);
    auto_play_enabled = capture_request_mask != 0 ||
                        (opt_auto_clip_seconds > 0 && opt_auto_clip_gameplay) ||
                        opt_gameplay_test[0] != 0;
    if (opt_gameplay_test[0])
    {
        /* Gameplay tests skip the logo/intro, then let the bot press Start on the
         * title/menu exactly like a player. Do not force --auto-start: that skips
         * the title screen, and mods whose updated script initialises the title
         * there exit with "exception while executing script 'updated'" (for
         * example Rocket Viper 2). An explicit --auto-start is still honoured. */
        opt_skip_intro = 1;
    }
    /* Capture runs keep the caller's --skip-intro/--auto-start choice: a title-only
     * capture must see the normal title screen, while gameplay captures ask for the
     * intro to be skipped in the command line. */
    fb_trace("argument parse: done engine='%s' pak='%s' save-dir='%s' list=%d pads=%d pad-test=%d fullscreen=%d scale=%d",
             opt_engine, pak ? pak : "(none)", save_dir, list, list_pads, pad_test, opt_fullscreen, opt_scale);
    if (savedir_given)
    {
        fb_trace_init(save_dir);
        fb_trace("trace now in save dir: %s", fb_trace_path());
    }

    ob_detect_set_legacy(opt_auto_legacy);

    {
        char gi_dir[2048], gi_key[1200];
        if (gi_find_info_dir(opt_gameinfo_dir[0] ? opt_gameinfo_dir : NULL,
                             update_exe_dir, gi_dir, sizeof(gi_dir)))
        {
            set_env_var("ROMSETBOR_GAMEINFO_DIR", gi_dir);
            if (!opt_gameinfo_dir[0])
                snprintf(opt_gameinfo_dir, sizeof(opt_gameinfo_dir), "%s", gi_dir);
        }
        if (game_arg_path[0])
        {
            compute_gameinfo_key(game_arg_path, gi_key, sizeof(gi_key));
            if (gi_key[0])
                set_env_var("ROMSETBOR_GAME_KEY", gi_key);
        }
    }

    if (gameinfo_mode)
    {
        int rc;
        if (!opt_gameinfo_out[0])
        {
            fprintf(stderr, "--out <dir> is required for --extract-info/--extract-info-all\n");
            return 1;
        }
        if (gameinfo_mode == 1)
        {
            if (!opt_gameinfo_src[0])
            {
                usage(argv[0]);
                return 1;
            }
            rc = gameinfo_extract_one(opt_gameinfo_src, opt_gameinfo_out,
                                      opt_gameinfo_data[0] ? opt_gameinfo_data : NULL,
                                      opt_gameinfo_force,
                                      opt_gameinfo_stats[0] ? opt_gameinfo_stats : NULL,
                                      update_exe_dir);
        }
        else
        {
            if (!opt_gameinfo_library[0])
            {
                usage(argv[0]);
                return 1;
            }
            rc = gameinfo_extract_all(opt_gameinfo_library, opt_gameinfo_out,
                                      opt_gameinfo_force,
                                      opt_gameinfo_stats[0] ? opt_gameinfo_stats : NULL,
                                      update_exe_dir);
        }
        return rc;
    }

    if (list_chars_mode)
    {
        int rc;
        char list_path[2048];
        char openbor_root[1200];
        fb_content_result content;
        if (!opt_list_chars_path[0])
        {
            usage(argv[0]);
            return 1;
        }
        if (!save_dir[0])
            default_save_dir();
        snprintf(openbor_root, sizeof(openbor_root), "%s/OpenBOR/", save_dir);
        fb_licenses_ensure_file(save_dir);
        snprintf(list_path, sizeof(list_path), "%s", opt_list_chars_path);
        if (fb_content_resolve(opt_list_chars_path, openbor_root, &content))
            snprintf(list_path, sizeof(list_path), "%s", content.path);
        fb_trace("--list-characters: begin src='%s'", opt_list_chars_path);
        rc = ob_list_characters(list_path, stdout);
        fb_trace("--list-characters: %s", rc == 0 ? "ok" : "FAILED");
        return rc;
    }

    if (detect_mode || detect_batch_mode)
    {
        int rc;
        char openbor_root[1200];
        if (!engine_values[0])
            retro_set_environment(environment_cb);
        if (!opt_detect_path[0] || (detect_batch_mode && !opt_detect_out[0]))
        {
            usage(argv[0]);
            return 1;
        }
        if (!save_dir[0])
            default_save_dir();
        snprintf(openbor_root, sizeof(openbor_root), "%s/OpenBOR/", save_dir);
        fb_licenses_ensure_file(save_dir);
        fb_trace("--detect-build: begin src='%s' batch=%d", opt_detect_path, detect_batch_mode);
        if (detect_batch_mode)
            rc = detect_build_batch(opt_detect_path, opt_detect_out, engine_values,
                                    opt_auto_legacy, openbor_root);
        else
            rc = detect_build_run(opt_detect_path, engine_values, opt_auto_legacy,
                                  openbor_root);
        fb_trace("--detect-build: %s", rc == 0 ? "ok" : "FAILED");
        return rc;
    }

    if (extract_mode)
    {
        int rc;
        char extract_path[2048];
        char openbor_root[1200];
        fb_content_result content;
        if (!save_dir[0])
            default_save_dir();
        snprintf(openbor_root, sizeof(openbor_root), "%s/OpenBOR/", save_dir);
        fb_licenses_ensure_file(save_dir);
        snprintf(extract_path, sizeof(extract_path), "%s", opt_extract_src);
        if (fb_content_resolve(opt_extract_src, openbor_root, &content))
            snprintf(extract_path, sizeof(extract_path), "%s", content.path);
        fb_trace("--extract-assets: begin src='%s' out='%s'", opt_extract_src, opt_extract_out);
        rc = asset_extract_run(extract_path, opt_extract_out);
        fb_trace("--extract-assets: %s", rc == 0 ? "ok" : "FAILED");
        return rc;
    }

    retro_set_environment(environment_cb);
    fb_trace("retro_set_environment: done");
    fb_trace("options: rewind=%d key='%s' state_slot=%d", opt_rewind,
             opt_rewind_key, opt_state_slot);
    if (list)
    {
        char *tok;
        fb_trace("--list-engines: begin");
        for (tok = strtok(engine_values, "|"); tok; tok = strtok(NULL, "|"))
            if (strcmp(tok, "auto"))
                printf("%s\n", tok);
        fb_trace("--list-engines: done");
        return 0;
    }
    if (!pak && !list_pads && !pad_test && !preview_mode && !extract_mode)
    {
        fb_trace("no game pak given, printing usage");
        usage(argv[0]);
        return 1;
    }
    if (pak && !valid_engine(opt_engine))
    {
        fb_trace("invalid engine '%s'", opt_engine);
        fprintf(stderr, "unknown engine '%s' (see --list-engines)\n", opt_engine);
        return 1;
    }

    if (opt_check_updates_at_startup && pak && ROMSETBOR_SELF_UPDATE)
    {
        if (su_is_studio_launch())
        {
            fb_trace("self-update: startup check disabled (launched from Romset Studio)");
        }
        else
        {
            SuCheck chk;
            if (su_check_update(su_installed_version(), &chk))
            {
                update_menu_check = chk;
                update_menu_check_valid = 1;
                fb_trace("self-update: startup check installed='%s' latest='%s' update=%d",
                         chk.installed, chk.latest, chk.update_available);
                if (chk.update_available)
                {
                    update_start_available = 1;
                    snprintf(update_start_latest, sizeof(update_start_latest), "%s", chk.latest);
                }
            }
            else
            {
                fb_trace("self-update: startup check failed: %s", chk.error);
            }
        }
    }

    fb_trace("SDL_SetMainReady: begin");
    SDL_SetMainReady();
    fb_trace("SDL_Init: begin");
    {
        Uint32 sdl_flags = SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK;
        if (!list_pads)
            sdl_flags |= SDL_INIT_VIDEO;
        if (!list_pads && !pad_test && !preview_mode)
            sdl_flags |= SDL_INIT_AUDIO;
        if (SDL_Init(sdl_flags) != 0)
        {
            fb_trace("SDL_Init: FAILED %s", SDL_GetError());
            fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
            return 1;
        }
    }
    fb_trace("SDL_Init: done video driver=%s", SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?");
    if (!save_dir[0])
        default_save_dir();
    fb_licenses_ensure_file(save_dir);
    if (!savedir_given)
    {
        fb_trace_init(save_dir);
        fb_trace("default save dir: %s", save_dir);
    }

    if (opt_ff_key[0] && strcmp(opt_ff_key, "none"))
    {
        ff_keycode = SDL_GetKeyFromName(opt_ff_key);
        if (ff_keycode == SDLK_UNKNOWN)
            fprintf(stderr, "warning: unknown fast-forward key '%s'\n", opt_ff_key);
    }
    quick_exit_keycode = SDL_GetKeyFromName(opt_quick_exit_key);
    if (quick_exit_keycode == SDLK_UNKNOWN)
        quick_exit_keycode = SDLK_ESCAPE;
    state_slot = opt_state_slot;
    if (state_slot < 1 || state_slot > FB_STATE_SLOTS)
        state_slot = 1;
    rewind_keycode = SDL_GetKeyFromName(opt_rewind_key);
    if (rewind_keycode == SDLK_UNKNOWN)
    {
        fprintf(stderr, "warning: unknown rewind key '%s', using Backspace\n", opt_rewind_key);
        rewind_keycode = SDLK_BACKSPACE;
    }
    fb_state_rewind_set_enabled(opt_rewind);
    parse_video_enums();
    fb_trace("video options: driver='%s' shader='%s' preset='%s' auto=%d scale=%s aspect=%s",
             opt_video_driver, opt_shader, opt_shader_preset, opt_shader_auto,
             opt_scale_mode, opt_aspect);
    if (!opt_capture_dir[0])
        snprintf(opt_capture_dir, sizeof(opt_capture_dir), "%s/captures", save_dir);
    capture_init(opt_capture_dir, opt_capture_shader);
    capture_set_request_mask(capture_request_mask);
    fb_trace("capture dir: %s (auto mask=0x%x)", capture_dir(), capture_request_mask);

    fb_trace("input init: begin save-dir='%s' controls='%s'", save_dir, opt_controls[0] ? opt_controls : "(default)");
    ob_input_init(save_dir, opt_controls[0] ? opt_controls : NULL, opt_analog);
    fartsbor_set_key_provider(host_macro_key_down);
    hk_config_path(opt_config);
    hk_set_enabled(!save_question_automation());
    hk_page_set_key_names(opt_ff_key, opt_rewind_key);
    fb_trace("input init: done (%d devices, controls '%s')", ob_input_device_count(), ob_input_controls_path());

    if (preview_mode)
    {
        int ok;
        fb_trace("--render-preview: begin in='%s' preset='%s' out='%s' %dx%d",
                 opt_preview_in, opt_preview_preset, opt_preview_out,
                 opt_preview_w, opt_preview_h);
        ok = gl_video_render_preview(opt_preview_in, opt_preview_preset,
                                     opt_preview_out, opt_preview_w, opt_preview_h);
        fb_trace("--render-preview: %s", ok ? "ok" : "FAILED");
        ob_input_shutdown();
        SDL_Quit();
        return ok ? 0 : 1;
    }

    if (list_pads)
    {
        fb_trace("--list-pads: begin");
        ob_input_print_json(stdout);
        fflush(stdout);
        fb_trace("--list-pads: done");
        ob_input_shutdown();
        SDL_Quit();
        return 0;
    }

    {
        int want_gl = !pad_test &&
                      strcmp(opt_video_driver, "sdl") != 0;
        Uint32 win_flags = SDL_WINDOW_RESIZABLE |
                           (opt_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        if (env_flag("ROMSETBOR_HIDDEN_WINDOW"))
            win_flags |= SDL_WINDOW_HIDDEN;

        if ((opt_shader[0] || opt_shader_preset[0] || opt_shader_auto) && !pad_test &&
            strcmp(opt_video_driver, "sdl") != 0)
            want_gl = 1;

        fb_trace("SDL_CreateWindow: begin video=%s (gl requested=%d)",
                 opt_video_driver, want_gl);
        window = SDL_CreateWindow("RomsetBOR", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  pad_test ? 960 : 640, pad_test ? 640 : 480,
                                  win_flags | (want_gl ? SDL_WINDOW_OPENGL : 0));
        fb_trace("SDL_CreateWindow: %s", window ? "done" : "FAILED");
        if (!window && want_gl)
        {
            fprintf(stderr, "video: OpenGL window failed (%s), falling back to SDL renderer\n",
                    SDL_GetError());
            fb_trace("SDL_CreateWindow: retry without OpenGL");
            window = SDL_CreateWindow("RomsetBOR", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      pad_test ? 960 : 640, pad_test ? 640 : 480, win_flags);
            want_gl = 0;
        }

        if (want_gl && window)
        {
            if (gl_video_init(window))
            {
                use_gl = 1;
                gl_video_set_scale_mode(scale_mode_enum);
                gl_video_set_aspect(aspect_mode_enum, aspect_custom_w, aspect_custom_h);
                gl_video_set_enabled(shader_enabled);
                fprintf(stderr, "video: OpenGL (%s)\n", gl_video_renderer_name());
            }
            else
            {
                fprintf(stderr, "video: OpenGL unavailable, falling back to SDL renderer\n");
                SDL_DestroyWindow(window);
                window = SDL_CreateWindow("RomsetBOR", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED,
                                          pad_test ? 960 : 640, pad_test ? 640 : 480,
                                          win_flags);
            }
        }

        if (!window)
        {
            fprintf(stderr, "SDL window: %s\n", SDL_GetError());
            ob_input_shutdown();
            SDL_Quit();
            return 1;
        }

        if (!use_gl)
        {
            fb_trace("SDL_CreateRenderer: begin");
            renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
            if (!renderer)
                renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
            if (!renderer)
            {
                fb_trace("SDL_CreateRenderer: FAILED %s", SDL_GetError());
                fprintf(stderr, "SDL window: %s\n", SDL_GetError());
                SDL_DestroyWindow(window);
                ob_input_shutdown();
                SDL_Quit();
                return 1;
            }
            fb_trace("SDL_CreateRenderer: done");
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        }
    }
    SDL_ShowCursor(opt_fullscreen ? SDL_DISABLE : SDL_ENABLE);

    if (pad_test)
    {
        fb_trace("--pad-test: begin");
        ob_input_pad_test(window, renderer);
        fb_trace("--pad-test: done");
        ob_input_shutdown();
        if (texture)
            SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }

    {
        fb_gameplay_options go;
        int capture_run = capture_request_mask != 0 ||
                          (opt_auto_clip_seconds > 0 && opt_auto_clip_gameplay);
        memset(&go, 0, sizeof(go));
        go.allow_cheats = opt_allow_cheats;
        go.skip_intro = opt_skip_intro;
        go.auto_start = opt_auto_start;
        go.quick_exit = opt_quick_exit;
        go.skip_outro = opt_skip_outro;
        go.skip_endings = opt_skip_endings;
        go.cheat_lives = opt_cheat_lives;
        go.cheat_credits = opt_cheat_credits;
        go.cheat_health = opt_cheat_health;
        go.cheat_onehit = opt_cheat_onehit;
        go.cheat_ammo = opt_cheat_ammo;
        go.cheat_special = opt_cheat_special;
        go.unlock_secrets = opt_unlock_secrets;
        snprintf(go.start_as, sizeof(go.start_as), "%s", opt_start_as);
        snprintf(go.cheat_status, sizeof(go.cheat_status), "%s", opt_cheat_status);
        snprintf(go.macros_file, sizeof(go.macros_file), "%s", opt_macros);
        go.macro_test = opt_macro_test;
        go.translation_file = opt_translation[0] ? opt_translation : NULL;
        go.dump_text_file = opt_dump_text[0] ? opt_dump_text : NULL;
        go.capture_mode = capture_run ? 1 : 0;
        if (capture_run)
        {
            /* Capture-only invincibility: god mode / infinite lives/credits/health
             * and no game/hiscore file writes (handled in the engines). */
            go.cheat_lives = 1;
            go.cheat_credits = 1;
            go.cheat_health = 1;
        }
        fb_trace("gameplay options: cheats=%d intro=%d auto=%d quick=%d outro=%d endings=%d lives=%d credits=%d health=%d onehit=%d ammo=%d special=%d unlock=%d capture=%d start_as='%s' translation='%s' dump='%s'",
                 go.allow_cheats, go.skip_intro, go.auto_start, go.quick_exit,
                 go.skip_outro, go.skip_endings,
                 go.cheat_lives, go.cheat_credits, go.cheat_health, go.cheat_onehit, go.cheat_ammo, go.cheat_special,
                 go.unlock_secrets, go.capture_mode, go.start_as[0] ? go.start_as : "-",
                 go.translation_file ? go.translation_file : "-",
                 go.dump_text_file ? go.dump_text_file : "-");
        fartsbor_set_gameplay_options(&go);
        fartsbor_set_saves_with_game(opt_saves_with_game &&
                                     !saves_with_game_disabled_for_mode());
    }

    fb_trace("retro_set_video_refresh/audio/input: begin");
    retro_set_video_refresh(video_cb);
    retro_set_audio_sample(audio_cb);
    retro_set_audio_sample_batch(audio_batch_cb);
    retro_set_input_poll(input_poll_cb);
    retro_set_input_state(input_state_cb);
    fb_trace("retro_init: begin");
    retro_init();
    fb_trace("retro_init: done");

    memset(&game, 0, sizeof(game));
    game.path = pak;
    if (opt_gameplay_test[0])
    {
        gameplay_test_begin(opt_gameplay_test, opt_gameplay_seconds, opt_gameplay_exit);
        gameplay_test_set_stop_after_fight_ms(opt_gameplay_stop_after_fight < 0 ? -1 :
                                              opt_gameplay_stop_after_fight * 1000);
    }
    fartsbor_set_save_question(save_question_answer, save_question_remembered);
    fb_trace("retro_load_game: begin pak='%s'", pak);
    if (!retro_load_game(&game))
    {
        int closed = quit;          /* window closed at the question */
        if (!closed)
            save_question_loaded(NULL);
        fb_trace("retro_load_game: FAILED");
        if (!closed)
            fprintf(stderr, "could not load %s\n", pak);
        gameplay_test_end("did not load");
        retro_deinit();
        ob_input_shutdown();
        SDL_Quit();
        return closed ? 0 : 1;
    }
    fb_trace("retro_load_game: done");
    /* retro_load_game() only returns after the engine's startup() has finished
     * (startup_done). Older engines write their log lines straight to
     * OpenBorLog, so log_cb never sees "Loading models ... Done!" and the
     * input/gameplay bots would otherwise stay blocked for the two-minute
     * fallback. The engine is loaded now: release the bots. */
    if (!engine_input_ready)
        engine_input_ready = 1;
    capture_set_engine(fartsbor_engine_id());
    retro_get_system_av_info(&av);
    fb_trace("av info: %ux%u fps=%.3f rate=%.1f", av.geometry.base_width, av.geometry.base_height,
             (double)av.timing.fps, (double)av.timing.sample_rate);
    core_fps = av.timing.fps > 0 ? av.timing.fps : 60.0;
    audio_rate = av.timing.sample_rate > 0 ? (int)(av.timing.sample_rate + 0.5) : 44100;
    set_geometry(av.geometry.base_width, av.geometry.base_height);
    apply_shader_selection((int)av.geometry.base_width);
    {
        char title[300];
        const char *name = strrchr(pak, '/');
        const char *bs = strrchr(pak, '\\');
        if (bs && (!name || bs > name))
            name = bs;
        snprintf(title, sizeof(title), "RomsetBOR - %s", name ? name + 1 : pak);
        SDL_SetWindowTitle(window, title);
    }

    {
        SDL_AudioSpec want, have;
        SDL_zero(want);
        want.freq = audio_rate;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        fb_trace("SDL_OpenAudioDevice: begin rate=%d", audio_rate);
        audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio_dev)
            SDL_PauseAudioDevice(audio_dev, 0);
        else
        {
            fb_trace("SDL_OpenAudioDevice: FAILED %s", SDL_GetError());
            fprintf(stderr, "no audio: %s\n", SDL_GetError());
        }
        fb_trace("SDL_OpenAudioDevice: %s", audio_dev ? "done" : "no device");
    }

    ob_overlay_init(&overlay, renderer);
    save_question_loaded(fartsbor_engine_id());
    if (update_start_available)
    {
        snprintf(notice_text, sizeof(notice_text), "Update available: %s (F1 menu)",
                 update_start_latest);
        notice_until = SDL_GetTicks() + 5000;
    }

    /* the core's frame rate from the performance counter; the audio queue is
       kept short (a late frame skips the wait, a full queue waits) */
    freq = SDL_GetPerformanceFrequency();
    next = SDL_GetPerformanceCounter();
    fb_trace("main loop: enter");
    state_test_parse();
    ff_test_parse();
    while (!quit)
    {
        Uint64 now;

        g_host_frame = frame_no;
        if (frame_no < 3 || frame_no % 600 == 0)
            fb_trace("main loop: frame %ld begin", frame_no);
        state_test_run(frame_no);
        ff_test_run(frame_no);
        if (quit)
            break;
        handle_events();
        if (!quit)
            handle_pads();
        if (!overlay_moves && !quit)
        {
            if (!test_weapon_checked)
            {
                const char *tw = getenv("ROMSETBOR_TEST_WEAPON");
                test_weapon_checked = 1;
                if (tw && tw[0])
                    test_weapon_slot = atoi(tw);
            }
            if (!test_weapon_done && test_weapon_slot >= 0 && fartsbor_engine_loaded() &&
                fartsbor_weapon_select(0, test_weapon_slot))
            {
                test_weapon_done = 1;
                fb_trace("test weapon slot %d selected", test_weapon_slot);
            }
            int ff_now, combo = 0;

            ob_input_poll();

            if (opt_quick_exit)
            {
                for (i = 0; i < MAX_PORTS; i++)
                {
                    if (ob_input_exit_game(i))
                        combo = 1;
                }
                if (combo)
                {
                    Uint32 nowms = SDL_GetTicks();
                    if (!quick_combo_start)
                        quick_combo_start = nowms;
                    else if (nowms - quick_combo_start >= 2000)
                    {
                        fb_trace("quick exit: Select+Start held for 2 s");
                        fartsbor_force_quick_exit();
                        quit = 1;
                    }
                }
                else
                    quick_combo_start = 0;
            }

            if (!quit)
            {
                int rewind_held = opt_rewind &&
                                  ((rewind_keycode != SDLK_UNKNOWN &&
                                    key_held(rewind_keycode)) ||
                                   hk_held(HK_REWIND) ||
                                   state_test_rewind_hold);
                static int rewind_ui_active;
                static int rewind_step_frames;
                static int rewind_refused;

                if (rewind_held && !fb_state_supported())
                {
                    /* say so once per press and keep the game running */
                    if (!rewind_refused)
                        rewind_unavailable_notice();
                    rewind_refused = 1;
                    rewind_held = 0;
                }
                else if (!rewind_held)
                    rewind_refused = 0;

                if (rewind_held)
                {
                    if (ff_active)
                    {
                        ff_log_event("off", "rewind");
                        ff_active = 0;
                        ff_latched = 0;
                        ff_prev = 0;
                        audio_suppressed = 0;
                        video_record_set_paused(0);
                    }
                    if (!rewind_ui_active)
                    {
                        rewind_ui_active = 1;
                        rewind_step_frames = 0;
                        fprintf(stderr, "[RomsetBOR] rewind: hold (%d steps available)\n",
                                fb_state_rewind_depth());
                        fb_trace("[RomsetBOR] rewind hold start depth=%d", fb_state_rewind_depth());
                    }
                    if (++rewind_step_frames >= 2)
                    {
                        rewind_step_frames = 0;
                        if (fb_state_rewind_available())
                        {
                            if (fb_state_rewind_step_back())
                            {
                                char msg[64];
                                snprintf(msg, sizeof(msg), "REWIND %d",
                                         fb_state_rewind_depth());
                                state_notice(msg, 200);
                            }
                        }
                    }
                    present_native_frame();
                }
                else
                {
                    if (rewind_ui_active)
                    {
                        rewind_ui_active = 0;
                        fb_state_rewind_finish_rewind();
                        fb_trace("[RomsetBOR] rewind released");
                    }
                    {
                        const char *ff_block = fast_forward_block_reason();
                        int ff_raw = (ff_keycode != SDLK_UNKNOWN && key_held(ff_keycode)) ||
                                     ob_input_fast_forward() || hk_held(HK_FAST_FORWARD) ||
                                     ff_test_hold;
                        int ff_was = ff_active;
                        if (ff_block)
                        {
                            if (ff_raw && !ff_blocked_logged)
                            {
                                ff_blocked_logged = 1;
                                ff_log_event("blocked", ff_block);
                            }
                            if (!ff_raw)
                                ff_blocked_logged = 0;
                            ff_latched = 0;
                            ff_prev = ff_raw;
                            ff_active = 0;
                        }
                        else
                        {
                            ff_blocked_logged = 0;
                            if (opt_ff_toggle)
                            {
                                if (ff_raw && !ff_prev)
                                    ff_latched = !ff_latched;
                            }
                            else
                                ff_latched = ff_raw;
                            ff_prev = ff_raw;
                            ff_active = ff_latched;
                        }
                        if (ff_active != ff_was)
                            ff_log_event(ff_active ? "on" : "off", NULL);

                        audio_suppressed = ff_active;
                        if (ff_active)
                            video_record_set_paused(1);
                        {
                            int frames = ff_active ? opt_ff_speed : 1;
                            int k;
                            for (k = 0; k < frames && !quit; k++)
                            {
                                ff_skip_present = ff_active && k < frames - 1;
                                if (k)
                                    ob_input_poll();
                                retro_run();
                                ff_skip_present = 0;
                                process_engine_frame();
                                if (opt_rewind)
                                    fb_state_rewind_tick();
                            }
                        }
                        video_record_set_paused(0);
                        audio_suppressed = 0;
                    }
                }
            }
        }
        else if (overlay_moves)
        {
            /* Paused: keep the last frame on screen and let the user switch
             * the player shown in the move list. */
            if (move_text[0] == 0)
                refresh_move_list();
        }
        if (frame_no < 3 || frame_no % 600 == 0)
            fb_trace("main loop: frame %ld end", frame_no);
        draw_overlays();
        if (use_gl)
            gl_video_end_frame();
        frame_no++;
        if (fartsbor_engine_loading())
        {
            /* startup() is still reading the model cache: do not hold it to 60 fps. */
            next = SDL_GetPerformanceCounter();
        }
        else
        {
            next += (Uint64)(freq / core_fps);
            now = SDL_GetPerformanceCounter();
            if (now < next)
            {
                Uint32 ms = (Uint32)((next - now) * 1000 / freq);
                if (ms > 0)
                    SDL_Delay(ms);
            }
            else if (now - next > freq / 4)
                next = now;                 /* far behind: no catching up */
        }
        if (audio_dev && !ff_active && !fartsbor_engine_loading())
            while (SDL_GetQueuedAudioSize(audio_dev) > (Uint32)(audio_rate / 5 * 4) && !quit)
                SDL_Delay(1);
    }

    fb_trace("main loop: exit after %ld frames", frame_no);
    if (gameplay_test_active())
        gameplay_test_end(NULL);
    fb_trace("retro_unload_game: begin");
    retro_unload_game();
    fb_trace("retro_unload_game: done");
    retro_deinit();
    if (video_record_active())
        video_record_stop();
    capture_shutdown();
    if (audio_dev)
        SDL_CloseAudioDevice(audio_dev);
    ob_overlay_free(&overlay);
    ob_input_shutdown();
    if (texture)
        SDL_DestroyTexture(texture);
    if (use_gl)
        gl_video_shutdown();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    fb_trace("=== romsetbor exit cleanly ===");
    return 0;
}
