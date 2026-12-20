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
#include "gl_video.h"
#include "capture.h"
#include "video_record.h"
#include "asset_extract.h"
#include "detect_build.h"
#include "detect.h"
#include "gameplay_test.h"
#include "self_update.h"
#include "fb_savestate.h"
#include "fb_licenses.h"
#include "fb_content.h"

#define MAX_PORTS 4
#ifndef ROMSETBOR_VERSION
#define ROMSETBOR_VERSION "1.0 beta 4"
#endif

/* Self-update is compiled out of non-Windows builds (Windows only). */
#ifdef _WIN32
#define ROMSETBOR_SELF_UPDATE 1
#else
#define ROMSETBOR_SELF_UPDATE 0
#endif

static char opt_engine[64] = "auto";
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
static int opt_quick_exit;
static char opt_quick_exit_key[64] = "Esc";
static int opt_rewind;
static char opt_rewind_key[64] = "Backspace";
static int opt_state_slot = 1;
static int state_slot = 1;
static int f1_selected;

/* Optional automated state test script (ROMSETBOR_STATE_TEST):
 * "frame:op[:arg];..." where op is save/load/slot/hash/quit/rewind_on/
 * rewind_off/rewind_hold_on/rewind_hold_off. Used by the test suite. */
typedef struct state_test_step { long frame; char op[24]; int arg; int done; } state_test_step;
static state_test_step state_test_steps[64];
static int state_test_count;
static int state_test_rewind_hold;
static int opt_skip_outro;
static int opt_skip_endings;
static int opt_check_updates_at_startup;
static int opt_cheat_lives;
static int opt_cheat_credits;
static int opt_cheat_health;
static int opt_cheat_onehit;
static int opt_unlock_secrets;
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
static int opt_capture_gameover_timeout = 30;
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

static int auto_clip_done;
static int auto_clip_started;
static int auto_clip_frames;
static int record_width, record_height;
static int record_fps = 60;
static int record_started_frame;

static char opt_extract_src[1024];
static char opt_extract_out[1024];
static int extract_mode;

static char opt_detect_path[2048];
static char opt_detect_out[2048];
static int detect_mode;
static int detect_batch_mode;
static int opt_auto_legacy;
static char opt_gameplay_test[1024];
static int opt_gameplay_seconds = 60;
static int opt_gameplay_exit;

static SDL_Keycode ff_keycode = SDLK_UNKNOWN;
static SDL_Keycode quick_exit_keycode = SDLK_ESCAPE;
static SDL_Keycode rewind_keycode = SDLK_BACKSPACE;
static int ff_latched;
static int ff_prev;
static Uint32 quick_combo_start;
static int audio_suppressed;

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
        uint16_t mask = (uint16_t)(ob_input_buttons((int)port) | synthetic_buttons[port]);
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

static void finish_auto_capture(void)
{
    if (capture_finished)
        return;
    capture_finished = 1;
    memset(synthetic_buttons, 0, sizeof(synthetic_buttons));
    capture_save_all();
    if (opt_capture_exit)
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

static void auto_synthetic_input(int state)
{
    uint16_t b = 0;
    int f = capture_state_frames;
    /* One tap of a few frames, repeated: the menu needs an edge, not a held button. */
    #define TAP(mask, first, period, len) \
        do { if (f >= (first) && ((f - (first)) % (period)) < (len)) b |= (mask); } while (0)
    switch (state)
    {
    case CAP_STATE_NONE:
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
         * opening dialogue and cutscene prompts without freezing the level. */
        if (f < 180)
        {
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_A, 12, 50, 3);
            TAP(1u << RETRO_DEVICE_ID_JOYPAD_B, 30, 70, 3);
        }
        if ((f / 240) % 2 == 0)
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
        else
            b |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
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

static void state_watch_tick(int state)
{
    if (state != capture_state)
    {
        fb_trace("capture: state %d -> %d (entities=%d, frame=%ld)",
                 capture_state, state, 0, engine_frames);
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
    if (state == CAP_STATE_GAMEPLAY)
        capture_gameplay_frames++;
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
        auto_synthetic_input(state);
    else
        memset(synthetic_buttons, 0, sizeof(synthetic_buttons));
}

static void auto_capture_tick(int state, int entities)
{
    uint32_t *argb = NULL;
    int w = 0, h = 0;
    int want;

    if (!capture_request_mask || capture_finished)
        return;
    if (capture_force_gameover_sent &&
        !(capture_done_mask & (1u << CAP_STATE_GAMEOVER)))
        capture_force_gameover_frames++;
    want = (capture_request_mask & (1u << state)) != 0;
    if (want && capture_state_frames >= 20 &&
        ((state == CAP_STATE_GAMEPLAY && capture_state_frames % 10 == 0) ||
         (state != CAP_STATE_GAMEPLAY && capture_state_frames % 12 == 0)) &&
        !(capture_done_mask & (1u << state)))
    {
        if (state != CAP_STATE_GAMEPLAY || capture_gameplay_frames <= opt_capture_play_seconds * 60)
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
    }
    /* --capture-force-gameover: once the gameplay candidate has been collected
     * (or the configured gameplay capture time elapsed), end the level as a
     * game over so the gameover capture can run without waiting for the bot to
     * die. Reset the state/stability window before the transition. */
    if (opt_capture_force_gameover && !capture_force_gameover_sent &&
        (capture_request_mask & (1u << CAP_STATE_GAMEOVER)) &&
        state == CAP_STATE_GAMEPLAY &&
        ((capture_has(CAP_STATE_GAMEPLAY) &&
          (capture_request_mask & (1u << CAP_STATE_GAMEPLAY))) ||
         capture_gameplay_frames >= opt_capture_play_seconds * 60))
    {
        capture_force_gameover_sent = 1;
        capture_force_gameover_frames = 0;
        capture_state_frames = 0;
        capture_reset_stability(CAP_STATE_GAMEOVER);
        fartsbor_force_gameover();
        fb_trace("capture: forcing gameover after %d gameplay frames (candidate=%d)",
                 capture_gameplay_frames, capture_has(CAP_STATE_GAMEPLAY));
    }
    if (state == CAP_STATE_GAMEPLAY && capture_gameplay_frames >= opt_capture_play_seconds * 60 &&
        capture_has(CAP_STATE_GAMEPLAY))
        capture_done_mask |= 1u << CAP_STATE_GAMEPLAY;
    else if ((state == CAP_STATE_STAGE || state == CAP_STATE_GAMEOVER) &&
             capture_has(state))
        /* Short stage menus and the game-over screen can disappear on the next
         * button press: the first collected candidate is the picture to keep. */
        capture_done_mask |= 1u << state;
    else if (state != CAP_STATE_GAMEPLAY && state != CAP_STATE_NONE &&
             capture_state_frames >= 180 && capture_has(state))
        capture_done_mask |= 1u << state;

    if ((capture_done_mask & capture_request_mask) == capture_request_mask)
        finish_auto_capture();
    else if ((capture_request_mask & (1u << CAP_STATE_GAMEOVER)) &&
             (capture_done_mask & (capture_request_mask & ~(1u << CAP_STATE_GAMEOVER))) ==
                 (capture_request_mask & ~(1u << CAP_STATE_GAMEOVER)) &&
             ((capture_gameplay_frames >= opt_capture_play_seconds * 60 &&
               capture_state_frames > opt_capture_gameover_timeout * 60) ||
              (capture_force_gameover_sent &&
               capture_force_gameover_frames > opt_capture_gameover_timeout * 60)))
    {
        fprintf(stderr, "capture: gameover did not occur within %d s, saving available states\n",
                opt_capture_gameover_timeout);
        finish_auto_capture();
    }
    else if (capture_total_frames > opt_capture_timeout * 60)
    {
        fprintf(stderr, "capture: timeout after %d s, saving available states\n",
                opt_capture_timeout);
        finish_auto_capture();
    }
}

static void auto_clip_tick(int state)
{
    if (opt_auto_clip_seconds <= 0 || auto_clip_done)
        return;
    if (!video_record_active())
    {
        int trigger = opt_auto_clip_gameplay
                          ? (state == CAP_STATE_GAMEPLAY && capture_gameplay_frames > 2 * 60)
                          : (state == CAP_STATE_TITLE && engine_frames > 2 * 60);
        if (trigger && record_start_now())
        {
            auto_clip_started = 1;
            auto_clip_frames = 0;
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
            if (opt_capture_exit)
            {
                /* Save the requested screenshots before quitting: the video snap can
                 * finish before the screenshot states are complete, and the old direct
                 * quit dropped title.png/gameplay.png from the capture folder. */
                if (capture_request_mask && !capture_finished)
                    finish_auto_capture();
                else
                    quit = 1;
            }
        }
    }
}

static void process_engine_frame(void)
{
    int entities = 0;
    int state;
    const uint32_t *fb;
    int fw = 0, fh = 0;
    engine_frames++;
    state = fartsbor_engine_state(&entities);
    if ((capture_request_mask || auto_play_enabled) && engine_frames % 60 == 0)
        fb_trace("capture: frame=%ld state=%d entities=%d", engine_frames, state, entities);
    state_watch_tick(state);
    fb = fartsbor_native_frame(&fw, &fh);
    gameplay_test_frame(state, entities, fb, fw, fh);
    if (gameplay_test_should_quit())
        quit = 1;
    if (gameplay_test_active() && !fartsbor_engine_loaded())
        gameplay_test_engine_exit(fartsbor_engine_exit_status());
    if (video_record_active() && !video_record_paused())
        record_one_frame();
    if (capture_request_mask && !capture_finished)
        auto_capture_tick(state, entities);
    if (opt_auto_clip_seconds > 0)
        auto_clip_tick(state);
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
    if (!fb_state_save_slot(state_slot, err, sizeof(err)))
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
    if (!fb_state_load_slot(state_slot, err, sizeof(err)))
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

static void state_test_parse(void)
{
    const char *env = getenv("ROMSETBOR_STATE_TEST");
    char buf[2048];
    char *tok, *save = NULL;
    if (!env || !env[0])
        return;
    snprintf(buf, sizeof(buf), "%s", env);
    for (tok = strtok_r(buf, ";,", &save); tok && state_test_count < 64;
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

static int f1_menu_count(void)
{
    int updates = ROMSETBOR_SELF_UPDATE && !su_is_studio_launch();
    return 4 + (updates ? 3 : 0);
}

static void f1_menu_label(int i, char *out, size_t out_size)
{
    switch (i)
    {
    case 0: snprintf(out, out_size, "Save state (F5) slot %d", state_slot); break;
    case 1: snprintf(out, out_size, "Load state (F7) slot %d", state_slot); break;
    case 2: snprintf(out, out_size, "State slot: %d (F6)", state_slot); break;
    case 3: snprintf(out, out_size, "Rewind: %s", opt_rewind ? "ON" : "OFF"); break;
    case 4: snprintf(out, out_size, "Check for updates"); break;
    case 5: snprintf(out, out_size, "Check at startup: %s",
                     opt_check_updates_at_startup ? "ON" : "OFF"); break;
    default:
    {
        char backup[256];
        su_latest_backup_name(update_exe_dir, backup, sizeof(backup));
        snprintf(out, out_size, "Rollback last update%s",
                 backup[0] ? "" : " (none)");
        break;
    }
    }
}

static void f1_menu_activate(int i)
{
    if (i == 0)
    {
        state_save_now();
        overlay_moves = 0;
    }
    else if (i == 1)
    {
        state_load_now();
        overlay_moves = 0;
    }
    else if (i == 2)
    {
        state_cycle_slot(1);
    }
    else if (i == 3)
    {
        opt_rewind = !opt_rewind;
        fb_state_rewind_set_enabled(opt_rewind);
        state_notice(opt_rewind ? "Rewind ON" : "Rewind OFF", 1800);
        fb_trace("[RomsetBOR] rewind %s", opt_rewind ? "on" : "off");
    }
    else if (i >= 4)
    {
        update_menu_selected = i - 4;
        update_menu_activate();
    }
}

/* Handle one key while the F1 options menu (page MENU) is open. */
static int f1_menu_key(SDL_Keycode sym)
{
    int n = f1_menu_count();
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
        if (f1_selected == 2)
            state_cycle_slot(sym == SDLK_RIGHT ? 1 : -1);
        else if (f1_selected == 3)
            f1_menu_activate(3);
        return 1;
    }
    if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE)
    {
        f1_menu_activate(f1_selected);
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
            if (opt_quick_exit && e.key.keysym.sym == quick_exit_keycode)
            {
                fartsbor_force_quick_exit();
                quit = 1;
            }
            else if (e.key.keysym.sym == SDLK_ESCAPE)
            {
                if (overlay_moves && !su_is_studio_launch() &&
                    update_menu_page != UM_PAGE_MENU)
                    update_menu_page = UM_PAGE_MENU;
                else
                    quit = 1;
            }
            else if (e.key.keysym.sym == SDLK_F11 ||
                     (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))
                toggle_fullscreen();
            else if (e.key.keysym.sym == SDLK_F1)
            {
                overlay_moves = !overlay_moves;
                update_menu_page = UM_PAGE_MENU;
                f1_selected = 0;
                if (overlay_moves)
                    refresh_move_list();
            }
            else if (e.key.keysym.sym == SDLK_F2)
                overlay_inputs = !overlay_inputs;
            else if (e.key.keysym.sym == SDLK_F5)
            {
                state_save_now();
                fb_trace("hotkey F5: save state slot %d", state_slot);
            }
            else if (e.key.keysym.sym == SDLK_F6)
            {
                state_cycle_slot(1);
                fb_trace("hotkey F6: state slot %d", state_slot);
            }
            else if (e.key.keysym.sym == SDLK_F7)
            {
                state_load_now();
                fb_trace("hotkey F7: load state slot %d", state_slot);
            }
            else if (overlay_moves &&
                     (update_menu_page == UM_PAGE_MENU
                          ? f1_menu_key(e.key.keysym.sym)
                          : update_menu_key(e.key.keysym.sym)))
            {
                /* consumed by the F1 options menu */
            }
            else if (e.key.keysym.sym == SDLK_F9)
            {
                record_toggle();
                fb_trace("hotkey F9: recording %s", video_record_active() ? "on" : "off");
            }
            else if (e.key.keysym.sym == SDLK_F12)
            {
                do_manual_screenshot();
                fb_trace("hotkey F12: screenshot");
            }
            else if (e.key.keysym.sym == SDLK_F3)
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
            }
            else if (e.key.keysym.sym == SDLK_F4)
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
            }
            else if (overlay_moves && e.key.keysym.sym >= SDLK_1 &&
                     e.key.keysym.sym <= SDLK_4)
            {
                overlay_player = (int)(e.key.keysym.sym - SDLK_1);
                refresh_move_list();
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
        int cols = (tex_w - 20) / 6;
        int maxlines = (tex_h - 20) / 8;
        size_t used = 0;
        int modal_y = 20;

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
        ob_overlay_rect(&overlay, 4, 4, tex_w - 8, tex_h - 8, 0xE8000000);
        if (modal_y < 8)
            modal_y = 8;
        ob_overlay_text(&overlay, 10, modal_y, wrapped, 0xFFFFFFFF, 1);
    }
}

static void draw_overlays(void)
{
    int p;
    int notice = notice_until && SDL_GetTicks() < notice_until;

    if (!overlay_moves && !overlay_inputs && !notice)
        return;
    if (overlay.width != tex_w || overlay.height != tex_h ||
        (!use_gl && !overlay.texture))
        if (!ob_overlay_resize(&overlay, tex_w > 0 ? tex_w : 320, tex_h > 0 ? tex_h : 240))
            return;

    ob_overlay_clear(&overlay);

    if (overlay_moves)
    {
        int entries = f1_menu_count();
        int y = 4;
        int i;
        int box_h = (entries + 2) * 10 + 4;
        int lines = 0;
        const char *s = move_text;

        ob_overlay_rect(&overlay, 4, 4, tex_w - 8, box_h, 0xE0000000);
        ob_overlay_text(&overlay, 10, 8,
                        "F1 OPTIONS  Up/Down: select  Enter: activate  F1: resume",
                        0xFFFFFF60, 1);
        for (i = 0; i < entries; i++)
        {
            char label[160], row[180];
            int selected = i == f1_selected;
            uint32_t color = selected ? 0xFFFFFF60 : 0xFFD0D0D0;
            f1_menu_label(i, label, sizeof(label));
            snprintf(row, sizeof(row), "%s %s", selected ? ">" : " ", label);
            ob_overlay_text(&overlay, 10, 18 + i * 10, row, color, 1);
        }
        while (*s)
        {
            if (*s++ == '\n')
                lines++;
        }
        y = 4 + box_h + 4;
        ob_overlay_rect(&overlay, 4, y, tex_w - 8, (lines + 2) * 8 + 8, 0xC8000000);
        ob_overlay_text(&overlay, 10, y + 4,
                        "MOVE LIST (F1: resume)  player 1-4: select",
                        0xFFFFFF60, 1);
        ob_overlay_text(&overlay, 10, y + 14, move_text, 0xFFFFFFFF, 1);
    }
    draw_update_overlay();

    if (overlay_inputs)
    {
        int base = tex_h - 10 - 4 * 10;
        ob_overlay_rect(&overlay, 0, base - 2, tex_w, tex_h - base + 2, 0xB0000000);
        ob_overlay_text(&overlay, 4, base, "INPUTS (F2)", 0xFFFFFF60, 1);
        for (p = 0; p < MAX_PORTS; p++)
        {
            char line[256];
            char log[200];
            ob_input_log_text(p, log, sizeof(log));
            snprintf(line, sizeof(line), "P%d: %s", p + 1, log[0] ? log : "-");
            ob_overlay_text(&overlay, 4, base + 9 + p * 9, line, 0xFFA0E0FF, 1);
        }
    }

    if (notice)
    {
        int tw = ob_overlay_text_width(notice_text, 1) + 12;
        ob_overlay_rect(&overlay, 4, 4, tw, 16, 0xE0000000);
        ob_overlay_text(&overlay, 10, 9, notice_text, 0xFFFFFF80, 1);
    }

    if (use_gl)
    {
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
    else if (!strcmp(key, "ff_speed") || !strcmp(key, "fast_forward_speed"))
    {
        int n = atoi(value);
        if (n < 2) n = 2;
        if (n > 8) n = 8;
        opt_ff_speed = n;
    }
    else if (!strcmp(key, "ff_toggle") || !strcmp(key, "fast_forward_toggle"))
        opt_ff_toggle = bool_value(value);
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
    else if (!strcmp(key, "unlock_secrets"))
        opt_unlock_secrets = bool_value(value);
    else if (!strcmp(key, "start_as"))
        snprintf(opt_start_as, sizeof(opt_start_as), "%s", value);
    else if (!strcmp(key, "cheat_status"))
        snprintf(opt_cheat_status, sizeof(opt_cheat_status), "%s", value);
    else if (!strcmp(key, "macros") || !strcmp(key, "macro_file") || !strcmp(key, "macros_file"))
        snprintf(opt_macros, sizeof(opt_macros), "%s", value);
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

static void load_config_file(const char *path)
{
    FILE *f;
    char line[1024];
    unsigned lineno = 0;

    if (!path || !path[0])
        return;
    f = fopen(path, "rb");
    if (!f)
        return;
    while (fgets(line, sizeof(line), f))
    {
        char *s = line, *eq;
        char key[128];
        lineno++;
        if (lineno == 1 && (unsigned char)s[0] == 0xEF &&
            (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;
        s = opt_trim(s);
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
            char *value = opt_trim(eq + 1);
            char *hash = strchr(value, '#');
            char *semi = strchr(value, ';');
            if (hash) *hash = 0;
            if (semi && (!hash || semi < hash)) *semi = 0;
            value = opt_trim(value);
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

static void usage(const char *argv0)
{
    fprintf(stderr,
            "RomsetBOR " ROMSETBOR_VERSION " (OpenBOR multi-engine) standalone - based on OpenBOR\n\n"
            "usage: %s [options] <game.pak | game-folder | game.zip>\n\n"
            "  --engine <name>   auto (default) or a version of --list-engines\n"
            "  --list-engines    print the engine versions built in\n"
            "  --list-pads       print connected pads as JSON and exit\n"
            "  --pad-test        live input diagnostics window (Esc exits)\n"
            "  --config <file>   load romsetbor.ini (default: next to the exe or save dir)\n"
            "  --controls <file> controller mapping file\n"
            "                    (default: <save dir>/romsetbor_controls.ini)\n"
            "  --allow-cheats    ignore a mod's nocheats setting and expose cheats\n"
            "  --skip-intro      skip startup logo and intro scene(s)\n"
            "  --auto-start      press Start through title screens to the main menu\n"
            "  --fast-forward-key <key>  hold/toggle key for fast-forward (default Tab)\n"
            "  --ff-speed <2-8>  fast-forward multiplier (default 4)\n"
            "  --ff-toggle       fast-forward is a toggle instead of hold\n"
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
            "  --unlock-secrets  make secret/hidden playable characters selectable\n"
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
            "  --capture-timeout <sec>   auto-capture timeout (default 90 total/30 gameover)\n"
            "  --capture-force-gameover  force game over once gameplay is captured\n"
            "  --capture-exit            exit after auto-capture/auto-clip\n"
            "  --capture-shader          capture post-shader output where possible\n"
            "  --capture-mute on|off     mute speakers during the capture (default on)\n"
            "  --capture-audio on|off    put game audio in the clip (default on)\n"
            "  --gameplay-test <json>    run the 60 s gameplay test and write the result\n"
            "  --gameplay-seconds <n>    gameplay test length (default 60)\n"
            "  --gameplay-exit           exit when the gameplay test finishes\n"
            "  --ffmpeg <path>           ffmpeg executable for F9/auto-clip\n"
            "  --auto-clip <seconds>     record a clip automatically\n"
            "  --auto-clip-gameplay      start the auto-clip in gameplay\n"
            "  --record-shader           record post-shader output\n"
            "  --extract-assets <pak|dir|zip> <outdir>  export images + assets.json\n"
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
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    fputc('"', f);
    for (; *p; p++)
    {
        switch (*p)
        {
        case '"': fputs("\\\"", f); break;
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n", f); break;
        case '\r': fputs("\\r", f); break;
        case '\t': fputs("\\t", f); break;
        case '\b': fputs("\\b", f); break;
        case '\f': fputs("\\f", f); break;
        default:
            if (*p < 0x20)
                fprintf(f, "\\u%04x", (unsigned)*p);
            else
                fputc((int)*p, f);
            break;
        }
    }
    fputc('"', f);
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
        else if (!strcmp(argv[i], "--fast-forward-key") && i + 1 < argc)
            set_option("fast_forward_key", argv[++i]);
        else if (!strcmp(argv[i], "--ff-speed") && i + 1 < argc)
            set_option("ff_speed", argv[++i]);
        else if (!strcmp(argv[i], "--ff-toggle"))
            set_option("ff_toggle", "on");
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
        else if (!strcmp(argv[i], "--unlock-secrets"))
            set_option("unlock_secrets", "on");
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
            pak = argv[i];
    }

    g_argc = argc;
    g_argv = argv;
    get_exe_dir(update_exe_dir, sizeof(update_exe_dir));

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
    fb_trace("capture dir: %s (auto mask=0x%x)", capture_dir(), capture_request_mask);

    fb_trace("input init: begin save-dir='%s' controls='%s'", save_dir, opt_controls[0] ? opt_controls : "(default)");
    ob_input_init(save_dir, opt_controls[0] ? opt_controls : NULL, opt_analog);
    fartsbor_set_key_provider(host_macro_key_down);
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

        if ((opt_shader[0] || opt_shader_preset[0] || opt_shader_auto) && !pad_test &&
            strcmp(opt_video_driver, "sdl") != 0)
            want_gl = 1;

        fb_trace("SDL_CreateWindow: begin video=%s (gl requested=%d)",
                 opt_video_driver, want_gl);
        window = SDL_CreateWindow("RomsetBOR", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  pad_test ? 960 : 640, pad_test ? 640 : 480,
                                  win_flags | (want_gl ? SDL_WINDOW_OPENGL : 0));
        fb_trace("SDL_CreateWindow: %s", window ? "done" : "FAILED");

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
        go.unlock_secrets = opt_unlock_secrets;
        snprintf(go.start_as, sizeof(go.start_as), "%s", opt_start_as);
        snprintf(go.cheat_status, sizeof(go.cheat_status), "%s", opt_cheat_status);
        snprintf(go.macros_file, sizeof(go.macros_file), "%s", opt_macros);
        go.macro_test = opt_macro_test;
        go.translation_file = opt_translation[0] ? opt_translation : NULL;
        go.dump_text_file = opt_dump_text[0] ? opt_dump_text : NULL;
        fb_trace("gameplay options: cheats=%d intro=%d auto=%d quick=%d outro=%d endings=%d lives=%d credits=%d health=%d onehit=%d unlock=%d start_as='%s' translation='%s' dump='%s'",
                 go.allow_cheats, go.skip_intro, go.auto_start, go.quick_exit,
                 go.skip_outro, go.skip_endings,
                 go.cheat_lives, go.cheat_credits, go.cheat_health, go.cheat_onehit,
                 go.unlock_secrets, go.start_as[0] ? go.start_as : "-",
                 go.translation_file ? go.translation_file : "-",
                 go.dump_text_file ? go.dump_text_file : "-");
        fartsbor_set_gameplay_options(&go);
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
        gameplay_test_begin(opt_gameplay_test, opt_gameplay_seconds, opt_gameplay_exit);
    fb_trace("retro_load_game: begin pak='%s'", pak);
    if (!retro_load_game(&game))
    {
        fb_trace("retro_load_game: FAILED");
        fprintf(stderr, "could not load %s\n", pak);
        gameplay_test_end("did not load");
        retro_deinit();
        ob_input_shutdown();
        SDL_Quit();
        return 1;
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
    while (!quit)
    {
        Uint64 now;

        if (frame_no < 3 || frame_no % 600 == 0)
            fb_trace("main loop: frame %ld begin", frame_no);
        state_test_run(frame_no);
        if (quit)
            break;
        handle_events();
        if (!overlay_moves && !quit)
        {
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
                                   state_test_rewind_hold);
                static int rewind_ui_active;
                static int rewind_step_frames;

                if (rewind_held)
                {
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
                    ff_now = (ff_keycode != SDLK_UNKNOWN && key_held(ff_keycode)) ||
                             ob_input_fast_forward();
                    if (opt_ff_toggle)
                    {
                        if (ff_now && !ff_prev)
                            ff_latched = !ff_latched;
                    }
                    else
                        ff_latched = ff_now;
                    ff_prev = ff_now;
                    {
                        static int ff_reported = -1;
                        if (ff_latched != ff_reported)
                        {
                            ff_reported = ff_latched;
                            fb_trace("fast-forward: %s (speed %d, toggle %d)",
                                     ff_latched ? "on" : "off", opt_ff_speed, opt_ff_toggle);
                        }
                    }

                    audio_suppressed = ff_latched;
                    video_record_set_paused(ff_latched);
                    {
                        int frames = ff_latched ? opt_ff_speed : 1;
                        int k;
                        for (k = 0; k < frames && !quit; k++)
                        {
                            if (k)
                                ob_input_poll();
                            retro_run();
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
        if (audio_dev && !ff_latched && !fartsbor_engine_loading())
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
