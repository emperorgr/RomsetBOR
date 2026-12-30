/*
 * FartsBOR (OpenBOR multi-engine) libretro core - libretro entry points.
 *
 * Several OpenBOR engine versions are linked into the core (see ob_api.h).
 * One is chosen per game: by the "Engine version" core option, by an
 * engine tag in the pak's file name (pak_tag.h), or automatically from the
 * contents of the .pak (detect.c). If the chosen
 * engine fails while loading the game, the next candidate is tried.
 *
 * OpenBOR is written as a blocking program: openborMain() never returns and
 * presents frames from deep inside its own loops. The engine therefore runs
 * on a libco cooperative thread and gives control back after each frame:
 *
 *   retro_run() --co_switch--> engine ... video_copy_screen()
 *                <--co_switch-- host yield_frame()
 *
 * Everything runs on the frontend's thread; the mixer is driven from
 * retro_run() while the engine is suspended. Only WebM playback (engine
 * 8025_webm) decodes in threads of its own.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <strings.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "libretro.h"
#include "libco.h"

#include "ob_api.h"
#include "detect.h"
#include "known_games.h"
#include "game_db.h"
#include "save_choice.h"
#include "pak_tag.h"
#include "fb_trace.h"
#include "fb_host.h"
#include "fb_state_dirs.h"
#include "fb_translation.h"
#include "fb_profile.h"
#include "fb_savestate.h"
#include "fb_saves.h"
#include "fb_module_id.h"
#include "pak_prepare.h"
#include "fb_content.h"
#include "fb_licenses.h"
#include "gameinfo.h"

/* where the Makefile links the core (0: no fixed address on this platform) */
#ifndef FB_CORE_BASE
#define FB_CORE_BASE 0
#endif
#define FPS              60.0
#define AUDIO_RATE       44100
#define ENGINE_STACK     (16 * 1024 * 1024)
#define PATH_LEN         1024

/* ------------------------------------------------------------------------ */
/* Available engines (oldest first)                                         */
/* ------------------------------------------------------------------------ */

typedef const ob_engine *(*engine_accessor)(void);

/* id: upstream build (detection vocabulary, data directory);
 * name: engine name in the core option and in pak tags (pak_tag.h);
 * webm: built with WebM video playback (preferred for paks with videos) */
/* extra: an extra engine (tools/engines_extra.txt); it can be auto-detected
 * in the full build (unless legacy mode) or chosen by hand, but is never
 * used as a blind fallback */
#define OB_ENGINE_DECLS
#include "engine_table.h"
#undef OB_ENGINE_DECLS
static const struct { int id; const char *name; int webm; int extra; engine_accessor get; } engines[] = {
#define OB_ENGINE_TABLE
#include "engine_table.h"
#undef OB_ENGINE_TABLE
};
#define MAX_ENGINES 64
/* value of the table's webm column for a fork of a build (6330-LNS): never
 * picked by build number, only by name, known game or game content */
#define ENGINE_VARIANT_LNS 2

/* tag names whose engine is another build (same sources) */
static const struct { const char *name, *engine; } engine_aliases[] = {
#define OB_ENGINE_ALIASES
#include "engine_table.h"
#undef OB_ENGINE_ALIASES
    { NULL, NULL }
};
#define NUM_ENGINES ((int)(sizeof(engines) / sizeof(engines[0])))

/* ------------------------------------------------------------------------ */
/* Frontend callbacks                                                       */
/* ------------------------------------------------------------------------ */

static retro_environment_t        environ_cb;
static retro_video_refresh_t      video_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t         input_poll_cb;
static retro_input_state_t        input_state_cb;
static retro_log_printf_t         log_cb;
static struct retro_rumble_interface rumble;
static int have_rumble;
static retro_perf_get_time_usec_t perf_get_time_usec;
static bool can_dupe;
static bool have_bitmasks;

/* ------------------------------------------------------------------------ */
/* State                                                                    */
/* ------------------------------------------------------------------------ */

enum { ENGINE_NONE, ENGINE_RUNNING, ENGINE_EXITED };

static const ob_engine *engine;            /* engine in use */
/* Host runtime cheat choices (OB_CHEAT_*).  Kept here, outside the engine's
 * save-state regions, so a restored state gets the current choices back. */
static unsigned int runtime_cheat_mask;

static void apply_runtime_cheats_to_engine(void)
{
    if (engine && engine->set_cheats)
        engine->set_cheats(runtime_cheat_mask);
}
static int engine_used[MAX_ENGINES];                /* engines already started (single use each) */
static cothread_t main_thread;
static cothread_t engine_thread;
static int engine_state = ENGINE_NONE;
static int engine_exit_status = 0;
static int frame_ready = 0;
static int unloading = 0;
static int loading = 0;                     /* inside retro_load_game() */
static int shutdown_requested = 0;
/* Set by the standalone host (--capture-force-gameover) and read by the active
 * engine through ob_engine_settings.force_gameover; the engine clears it when
 * applied at the start of update_ents(). */
static int host_force_gameover_request = 0;

/* Active content identity for save states (original pak path/hash). */
static uint64_t active_pak_hash = 0;
static uint64_t active_pak_size = 0;
static char active_pak_path[PATH_LEN];
static char active_content_path[PATH_LEN];
static int active_content_is_folder = 0;
static int active_content_from_zip = 0;

static uint64_t frame_count = 0;
static uint64_t virtual_usec = 0;

static int host_state_region(int index, void **lo, void **hi)
{
    if (!engine || !engine->state_region)
        return 0;
    return engine->state_region(index, lo, hi);
}

static void host_state_preserve(void *ctx, int ctx_size)
{
    if (engine && engine->state_preserve)
        engine->state_preserve(ctx, ctx_size);
}

static int host_state_fixup(void *ctx)
{
    int ok = 1;
    if (engine && engine->state_fixup)
        ok = engine->state_fixup(ctx);
    if (ok)
        apply_runtime_cheats_to_engine();
    return ok;
}

static const char *host_state_block_reason(void)
{
    if (engine && engine->state_block_reason)
        return engine->state_block_reason();
    return NULL;
}

static uint64_t host_state_clock_get(void)
{
    return frame_count;
}

static void host_state_clock_set(uint64_t clock)
{
    frame_count = clock;
    virtual_usec = (uint64_t)(frame_count * 1000000.0 / FPS);
}

/* libretro save states (retro_serialize) */
static size_t serialize_size;           /* fixed from the first answer on */
static int state_loaded;                /* tell the frontend the video size */
static unsigned long run_count;         /* retro_run() calls */
static unsigned long serialize_last_run;
static int serialize_burst;             /* saves in quick succession */
static char state_last_msg[256];
static unsigned long state_last_msg_run;

static int mode_known = 0;
static int av_width = 320, av_height = 240;
static int av_max_width = 320, av_max_height = 240;

static int16_t audio_buffer[(AUDIO_RATE / 50 + 16) * 2];
static double audio_frac = 0.0;

/* Host/core fast-forward state.  The standalone host drives fast-forward by
 * calling retro_run() several times per displayed frame; a libretro frontend
 * can also trigger the core-side option below with a gamepad button, while
 * the frontend's own fast-forward (RETRO_ENVIRONMENT_GET_FASTFORWARDING) is
 * always respected and never multiplied on top of the core loop. */
static int opt_ff_button;              /* RETRO_DEVICE_ID_JOYPAD_* bitmask, 0 = off */
static int opt_ff_toggle;              /* toggle instead of hold */
static int opt_ff_speed = 4;           /* 2, 4 or 8 */
static int opt_ff_allow_automation;    /* allow during capture/replay/netplay */
static uint32_t polled_buttons[4];
static int core_ff_latched;
static int core_ff_prev;
static int core_ff_internal;           /* internal multi-tick fast-forward active */
static int frontend_ff_active;
static int netplay_active;
static uint64_t core_ff_start_frame;
static unsigned long core_ff_start_calls;
static unsigned long core_ff_msg_calls;
static char core_ff_last_msg[64];

static char last_error[512];

/* core options read while running (see update_options()) */
static int opt_analog = 1;
static int opt_rumble = 1;
static int opt_gamma = 0;                  /* OpenBOR scale, -255..255, 0 = off */
static uint8_t gamma_lut[256];
static uint32_t *gamma_buffer = NULL;
static size_t gamma_buffer_size = 0;

/* Batch E2 gameplay/text options (set by the standalone host). */
static fb_gameplay_options gameplay_options;
static int gameplay_options_set;
/* OB_PROFILE_* chosen from the game path in retro_load_game(). */
static int active_profile = OB_PROFILE_NONE;
static int unlock_lns_game;     /* ob_engine_settings.lns_game */
static char translation_path[1024];
static char dump_text_path[1024];

static void core_log(int level, const char *fmt, ...);
static int (*key_provider)(const char *name);

void fartsbor_set_key_provider(int (*fn)(const char *name))
{
    key_provider = fn;
}

static int host_raw_key_down(const char *name)
{
    return (key_provider && name) ? key_provider(name) : 0;
}

static void set_host_env(const char *name, const char *value)
{
    if (!name)
        return;
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value && value[0])
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

static unsigned int gameplay_cheat_mask(const fb_gameplay_options *options)
{
    unsigned int mask = 0;
    if (!options)
        return 0;
    if (options->cheat_lives) mask |= OB_CHEAT_LIVES;
    if (options->cheat_credits) mask |= OB_CHEAT_CREDITS;
    if (options->cheat_health) mask |= OB_CHEAT_HEALTH;
    if (options->cheat_onehit) mask |= OB_CHEAT_ONEHIT;
    if (options->cheat_ammo) mask |= OB_CHEAT_AMMO;
    if (options->cheat_special) mask |= OB_CHEAT_SPECIAL;
    return mask;
}

static unsigned int cheat_bit_from_token(const char *token, int *clear)
{
    char t[64];
    size_t n = 0;
    const char *p = token;
    *clear = 0;
    while (*p && isspace((unsigned char)*p))
        p++;
    if (*p == '-' || *p == '!' || *p == '+')
    {
        *clear = (*p != '+');
        p++;
    }
    if ((p[0] == 'n' || p[0] == 'N') && (p[1] == 'o' || p[1] == 'O') && p[2] == '_')
    {
        *clear = 1;
        p += 3;
    }
    while (*p && !isspace((unsigned char)*p) && *p != ',' && *p != ';' && n + 1 < sizeof(t))
        t[n++] = (char)tolower((unsigned char)*p++);
    t[n] = 0;
    if (!t[0])
        return 0;
    if (!strcmp(t, "lives") || !strcmp(t, "life") ||
        !strcmp(t, "infinite_lives") || !strcmp(t, "inf_lives"))
        return OB_CHEAT_LIVES;
    if (!strcmp(t, "credits") || !strcmp(t, "credit") ||
        !strcmp(t, "infinite_credits") || !strcmp(t, "inf_credits"))
        return OB_CHEAT_CREDITS;
    if (!strcmp(t, "health") || !strcmp(t, "hp") ||
        !strcmp(t, "infinite_health") || !strcmp(t, "inf_health"))
        return OB_CHEAT_HEALTH;
    if (!strcmp(t, "onehit") || !strcmp(t, "one_hit") || !strcmp(t, "one-hit") ||
        !strcmp(t, "onehitkills") || !strcmp(t, "one_hit_kills") ||
        !strcmp(t, "instakill"))
        return OB_CHEAT_ONEHIT;
    if (!strcmp(t, "ammo") || !strcmp(t, "infinite_ammo") || !strcmp(t, "inf_ammo"))
        return OB_CHEAT_AMMO;
    if (!strcmp(t, "special") || !strcmp(t, "special_gauge") || !strcmp(t, "gauge") ||
        !strcmp(t, "mp") || !strcmp(t, "energy") ||
        !strcmp(t, "infinite_special") || !strcmp(t, "infinite_gauge") ||
        !strcmp(t, "infinite_mp") || !strcmp(t, "infinite_energy") ||
        !strcmp(t, "inf_special") || !strcmp(t, "inf_gauge") ||
        !strcmp(t, "inf_mp") || !strcmp(t, "inf_energy"))
        return OB_CHEAT_SPECIAL;
    if (!strcmp(t, "stealth") || !strcmp(t, "untargetable") || !strcmp(t, "no_target") ||
        !strcmp(t, "notarget") || !strcmp(t, "unseen") ||
        !strcmp(t, "invisible_to_enemies") || !strcmp(t, "hide_from_enemies"))
        return OB_CHEAT_STEALTH;
    if (!strcmp(t, "invincible") || !strcmp(t, "invulnerable") ||
        !strcmp(t, "god") || !strcmp(t, "godmode") || !strcmp(t, "god_mode"))
        return OB_CHEAT_INVINCIBLE;
    if (!strcmp(t, "hidden") || !strcmp(t, "hide") || !strcmp(t, "vanish") ||
        !strcmp(t, "invisible_sprite") || !strcmp(t, "hide_sprite") ||
        !strcmp(t, "no_sprite"))
        return OB_CHEAT_HIDDEN;
    if (!strcmp(t, "invisible") || !strcmp(t, "invisibility"))
        return OB_CHEAT_STEALTH | OB_CHEAT_HIDDEN;
    if (!strcmp(t, "all"))
        return OB_CHEAT_ALL;
    if (!strcmp(t, "none") || !strcmp(t, "off"))
    {
        *clear = 1;
        return OB_CHEAT_ALL;
    }
    return 0;
}

static unsigned int parse_cheat_env_string(const char *value, unsigned int mask)
{
    while (value && *value)
    {
        char token[64];
        size_t n = 0;
        int clear = 0;
        unsigned int bit;
        const char *start;
        while (*value && (isspace((unsigned char)*value) || *value == ',' || *value == ';'))
            value++;
        start = value;
        while (*value && !isspace((unsigned char)*value) && *value != ',' && *value != ';')
        {
            value++;
            n++;
        }
        /* an over-long token is dropped whole, not split into a shorter prefix and a tail */
        if (!n || n >= sizeof(token))
            continue;
        memcpy(token, start, n);
        token[n] = 0;
        bit = cheat_bit_from_token(token, &clear);
        if (!bit)
            continue;
        if (clear)
            mask &= ~bit;
        else
            mask |= bit;
    }
    return mask;
}

/* Test-only: ROMSETBOR_TEST_CHEATS / ROMSETBOR_RUNTIME_CHEATS, a comma or
 * space separated list of toggle names (optionally prefixed with '-'/'!'). */
static unsigned int test_cheat_mask_from_env(void)
{
    unsigned int mask = 0;
    const char *v = getenv("ROMSETBOR_TEST_CHEATS");
    if (v)
        mask = parse_cheat_env_string(v, mask);
    v = getenv("ROMSETBOR_RUNTIME_CHEATS");
    if (v)
        mask = parse_cheat_env_string(v, mask);
    return mask & OB_CHEAT_ALL;
}


void fartsbor_set_gameplay_options(const fb_gameplay_options *options)
{
    fb_translation_clear();
    fb_text_dump_close();
    host_force_gameover_request = 0;
    memset(&gameplay_options, 0, sizeof(gameplay_options));
    translation_path[0] = 0;
    dump_text_path[0] = 0;
    runtime_cheat_mask = test_cheat_mask_from_env();

    if (!options)
    {
        apply_runtime_cheats_to_engine();
        return;
    }
    gameplay_options = *options;
    gameplay_options_set = 1;
    runtime_cheat_mask = gameplay_cheat_mask(&gameplay_options) | test_cheat_mask_from_env();
    apply_runtime_cheats_to_engine();
    /* Macro options are internal process plumbing to every engine build
     * (including extra builds that predate the set_settings hook). */
    if (options->macros_file[0])
        set_host_env("ROMSETBOR_MACROS_FILE", options->macros_file);
    if (options->macro_test)
        set_host_env("ROMSETBOR_MACRO_TEST", "1");
    if (options->translation_file && options->translation_file[0])
    {
        snprintf(translation_path, sizeof(translation_path), "%s", options->translation_file);
        if (fb_translation_load(translation_path))
            core_log(RETRO_LOG_INFO, "Translation loaded: %s\n", translation_path);
        else
            core_log(RETRO_LOG_WARN, "Translation '%s': %s\n", translation_path,
                     fb_translation_error());
    }
    if (options->dump_text_file && options->dump_text_file[0])
    {
        snprintf(dump_text_path, sizeof(dump_text_path), "%s", options->dump_text_file);
        if (fb_text_dump_open(dump_text_path))
            core_log(RETRO_LOG_INFO, "Displayed text will be dumped to: %s\n", dump_text_path);
        else
            core_log(RETRO_LOG_WARN, "Cannot open text dump file: %s\n", dump_text_path);
    }
}

void fartsbor_force_quick_exit(void)
{
    ob_engine_settings settings;

    gameplay_options.quick_exit = 1;
    gameplay_options.skip_outro = 1;
    if (!engine || !engine->set_settings)
        return;

    memset(&settings, 0, sizeof(settings));
    settings.api_version = OB_API_VERSION;
    settings.allow_cheats = gameplay_options.allow_cheats;
    settings.skip_intro = gameplay_options.skip_intro;
    settings.auto_start = gameplay_options.auto_start;
    settings.bot_mode = gameplay_options.bot_mode;
    settings.quick_exit = 1;
    settings.skip_outro = 1;
    settings.skip_endings = gameplay_options.skip_endings;
    settings.cheat_lives = gameplay_options.cheat_lives;
    settings.cheat_credits = gameplay_options.cheat_credits;
    settings.cheat_health = gameplay_options.cheat_health;
    settings.cheat_onehit = gameplay_options.cheat_onehit;
    settings.cheat_ammo = gameplay_options.cheat_ammo;
    settings.unlock_secrets = gameplay_options.unlock_secrets;
    settings.lns_game = unlock_lns_game;
    settings.compat_profile = active_profile;
    settings.force_gameover = &host_force_gameover_request;
    settings.capture_mode = gameplay_options.capture_mode;
    snprintf(settings.start_as, sizeof(settings.start_as), "%s", gameplay_options.start_as);
    snprintf(settings.cheat_status, sizeof(settings.cheat_status), "%s", gameplay_options.cheat_status);
    engine->set_settings(&settings);
    apply_runtime_cheats_to_engine();
}

void fartsbor_force_gameover(void)
{
    host_force_gameover_request = 1;
}

/* Runtime toggle for the capture bot: lets the engine's own auto-start
 * navigation drive custom level-based menus once requested pre-game states
 * (title/select/stage) have been captured. */
void fartsbor_set_bot_mode(int mode)
{
    gameplay_options.bot_mode = mode;
    /* Re-send the settings with the current auto-start choice. */
    fartsbor_set_auto_start(gameplay_options.auto_start);
}

void fartsbor_set_auto_start(int enabled)
{
    ob_engine_settings settings;

    gameplay_options.auto_start = enabled ? 1 : 0;
    if (!engine || !engine->set_settings)
        return;
    memset(&settings, 0, sizeof(settings));
    settings.api_version = OB_API_VERSION;
    settings.allow_cheats = gameplay_options.allow_cheats;
    settings.skip_intro = gameplay_options.skip_intro;
    settings.auto_start = gameplay_options.auto_start;
    settings.bot_mode = gameplay_options.bot_mode;
    settings.quick_exit = gameplay_options.quick_exit;
    settings.skip_outro = gameplay_options.skip_outro || gameplay_options.quick_exit;
    settings.skip_endings = gameplay_options.skip_endings;
    settings.cheat_lives = gameplay_options.cheat_lives;
    settings.cheat_credits = gameplay_options.cheat_credits;
    settings.cheat_health = gameplay_options.cheat_health;
    settings.cheat_onehit = gameplay_options.cheat_onehit;
    settings.cheat_ammo = gameplay_options.cheat_ammo;
    settings.unlock_secrets = gameplay_options.unlock_secrets;
    settings.lns_game = unlock_lns_game;
    settings.compat_profile = active_profile;
    settings.force_gameover = &host_force_gameover_request;
    settings.capture_mode = gameplay_options.capture_mode;
    snprintf(settings.start_as, sizeof(settings.start_as), "%s", gameplay_options.start_as);
    snprintf(settings.cheat_status, sizeof(settings.cheat_status), "%s", gameplay_options.cheat_status);
    engine->set_settings(&settings);
    apply_runtime_cheats_to_engine();
}

unsigned int fartsbor_get_cheats(void)
{
    if (engine && engine->get_cheats)
        return engine->get_cheats();
    return runtime_cheat_mask;
}

void fartsbor_set_cheats(unsigned int mask)
{
    runtime_cheat_mask = mask & OB_CHEAT_ALL;
    apply_runtime_cheats_to_engine();
}

int fartsbor_get_cheat(unsigned int cheat)
{
    return (fartsbor_get_cheats() & cheat) != 0;
}

void fartsbor_set_cheat(unsigned int cheat, int enabled)
{
    unsigned int mask = runtime_cheat_mask;
    if (enabled)
        mask |= cheat;
    else
        mask &= ~cheat;
    fartsbor_set_cheats(mask);
}

/* ------------------------------------------------------------------------ */
/* Helpers                                                                  */
/* ------------------------------------------------------------------------ */

static void core_log(int level, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (log_cb)
        log_cb((enum retro_log_level)level, "[RomsetBOR] %s", buf);
    else
        fprintf(stderr, "[RomsetBOR] %s", buf);
}

static void show_message(const char *msg, unsigned frames)
{
    struct retro_message rmsg;
    if (!environ_cb) return;
    rmsg.msg = msg;
    rmsg.frames = frames;
    environ_cb(RETRO_ENVIRONMENT_SET_MESSAGE, &rmsg);
}

/* --saves-with-game log/notice lines go through the normal host services. */
static void fb_saves_host_log(const char *line)
{
    core_log(RETRO_LOG_INFO, "[RomsetBOR] %s\n", line ? line : "");
}

static void fb_saves_host_notice(const char *text)
{
    show_message(text, 240);
}

void fartsbor_set_saves_with_game(int enabled)
{
    fb_saves_set_enabled(enabled);
}

static void advance_virtual_clock(void)
{
    frame_count++;
    virtual_usec = (uint64_t)(frame_count * 1000000.0 / FPS);
}

static void make_dir(const char *path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0777);
#endif
}

static void make_dir_p(const char *path)
{
    char tmp[PATH_LEN];
    size_t n, i;
    if (!path || !path[0] || strlen(path) >= sizeof(tmp))
        return;
    snprintf(tmp, sizeof(tmp), "%s", path);
    n = strlen(tmp);
    for (i = 1; i < n; i++)
    {
        if (tmp[i] == '/' || tmp[i] == '\\')
        {
            char c = tmp[i];
            tmp[i] = 0;
            if (tmp[0] && !(strlen(tmp) == 2 && tmp[1] == ':'))
                make_dir(tmp);
            tmp[i] = c;
        }
    }
    make_dir(tmp);
}

/* ------------------------------------------------------------------------ */
/* Host services (called on the engine coroutine)                           */
/* ------------------------------------------------------------------------ */

static void engine_resumed(void)
{
    if (unloading)
        engine->shutdown(); /* normally never returns */
}

/* Functions that are on the engine's stack when a save state is taken must not
 * carry a stack-protector value: it differs in every process, so a state
 * loaded after a restart would be reported as a smashed stack. */
#if defined(__has_attribute)
#if __has_attribute(no_stack_protector)
#define FB_ENGINE_STACK __attribute__((no_stack_protector))
#endif
#endif
#ifndef FB_ENGINE_STACK
#define FB_ENGINE_STACK __attribute__((optimize("no-stack-protector")))
#endif

static FB_ENGINE_STACK void host_yield_frame(void)
{
    static unsigned long yields;
    if (unloading || engine_state != ENGINE_RUNNING)
        return;
    frame_ready = 1;
    yields++;
    if (yields <= 10 || yields % 600 == 0)
        fb_trace("host_yield_frame #%lu: co_switch->main (frame_ready=1)", yields);
    co_switch(main_thread);
    if (yields <= 10)
        fb_trace("host_yield_frame #%lu: resumed, unloading=%d", yields, unloading);
    engine_resumed();
}

static FB_ENGINE_STACK void host_yield_idle(void)
{
    static unsigned long yields;
    if (unloading || engine_state != ENGINE_RUNNING)
    {
        advance_virtual_clock(); /* cannot hand control back: let time pass */
        return;
    }
    yields++;
    if (yields <= 10 || yields % 600 == 0)
        fb_trace("host_yield_idle #%lu: co_switch->main", yields);
    co_switch(main_thread);
    if (yields <= 10)
        fb_trace("host_yield_idle #%lu: resumed, unloading=%d", yields, unloading);
    engine_resumed();
}

static int host_unloading(void)
{
    return unloading;
}

static void host_shutdown_message(int status, const char *msg)
{
    if (status == 0 || !msg)
        return;
    snprintf(last_error, sizeof(last_error), "%s", msg);
    core_log(RETRO_LOG_ERROR, "[%s] %s\n", engine->id, msg);
    if (!loading)
        show_message(last_error, 600);
}

static unsigned host_realtime_ms(void)
{
    if (perf_get_time_usec)
        return (unsigned)(perf_get_time_usec() / 1000);
#if defined(CLOCK_MONOTONIC)
    {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return (unsigned)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
    }
#else
    return (unsigned)(clock() * 1000 / CLOCKS_PER_SEC);
#endif
}

static uint64_t host_virtual_usec(void)
{
    return virtual_usec;
}

void retro_get_system_av_info(struct retro_system_av_info *info);

static void host_video_mode_changed(int width, int height)
{
    av_width = width;
    av_height = height;

    if (!mode_known || loading)
    {
        /* reported by retro_get_system_av_info() after loading */
        mode_known = 1;
        if (width > av_max_width) av_max_width = width;
        if (height > av_max_height) av_max_height = height;
        return;
    }

    if (width > av_max_width || height > av_max_height)
    {
        struct retro_system_av_info info;
        if (width > av_max_width) av_max_width = width;
        if (height > av_max_height) av_max_height = height;
        retro_get_system_av_info(&info);
        environ_cb(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &info);
    }
    else
    {
        struct retro_game_geometry geom;
        geom.base_width = width;
        geom.base_height = height;
        geom.max_width = av_max_width;
        geom.max_height = av_max_height;
        geom.aspect_ratio = (float)width / (float)height;
        environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &geom);
    }
}

static void host_set_rumble(int port, uint16_t strength)
{
    if (!have_rumble) return;
    if (!opt_rumble) strength = 0;
    rumble.set_rumble_state(port, RETRO_RUMBLE_STRONG, strength);
    rumble.set_rumble_state(port, RETRO_RUMBLE_WEAK, strength);
}

static char engine_stage[256];

static void host_log(int level, const char *msg)
{
    const char *p;
    if (msg && (p = strstr(msg, "Level Loaded:")) != NULL)
    {
        const char *q = strchr(p, '\'');
        if (q)
        {
            size_t n = 0;
            q++;
            while (q[n] && q[n] != '\'' && n + 1 < sizeof(engine_stage))
                n++;
            memcpy(engine_stage, q, n);
            engine_stage[n] = 0;
        }
    }
    core_log(level, "[%s] %s", engine ? engine->id : "-", msg);
}

const char *fartsbor_engine_stage(void)
{
    return engine_stage;
}

int fartsbor_engine_exit_status(void)
{
    return engine_exit_status;
}

static void host_engine_exit(int status)
{
    fb_trace("host_engine_exit: status=%d (engine=%s)", status, engine ? engine->id : "-");
    engine_exit_status = status;
    engine_state = ENGINE_EXITED;
    for (;;)
        co_switch(main_thread);
}

static const ob_host host = {
    OB_API_VERSION,
    host_yield_frame,
    host_yield_idle,
    host_unloading,
    host_shutdown_message,
    host_realtime_ms,
    host_virtual_usec,
    host_video_mode_changed,
    host_set_rumble,
    host_log,
    host_engine_exit,
    host_raw_key_down,
};

static FB_ENGINE_STACK void engine_entry(void)
{
    fb_trace("engine_entry: begin (engine=%s)", engine ? engine->id : "-");
    engine->main();
    fb_trace("engine_entry: engine->main() returned");
    host_engine_exit(0);
}

/* ------------------------------------------------------------------------ */
/* Core options                                                             */
/* ------------------------------------------------------------------------ */

static int engine_by_name(const char *name)
{
    int i;
    for (i = 0; engine_aliases[i].name; i++)
        if (!strcasecmp(engine_aliases[i].name, name)) name = engine_aliases[i].engine;
    for (i = 0; i < NUM_ENGINES; i++)
        if (!strcasecmp(engines[i].name, name)) return i;
    return -1;
}

/* engine index forced in the core options, -1 for auto */
static int option_engine(void)
{
    struct retro_variable var = { "openbor_engine", NULL };
    if (environ_cb && environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
        return engine_by_name(var.value);
    return -1;
}

static const char *get_option(const char *key)
{
    struct retro_variable var;
    var.key = key;
    var.value = NULL;
    if (environ_cb && environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var))
        return var.value;
    return NULL;
}

/* OpenBOR's own gamma curve (palette.c), -255..255 */
static void build_gamma_lut(int g)
{
    int v;
    for (v = 0; v < 256; v++)
    {
        long r = g <= 0 ? ((long)v * (65025 + (255 - v) * g)) / 65025
                        : 255 - (((long)(255 - v) * (65025 + v * -g)) / 65025);
        gamma_lut[v] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
    }
}

/* Options that apply immediately (the engine version applies on load). */
static int parse_ff_button(const char *v)
{
    if (!v || !v[0] || !strcasecmp(v, "disabled") || !strcasecmp(v, "none") ||
        !strcasecmp(v, "off"))
        return 0;
    if (!strcasecmp(v, "r2"))
        return 1 << RETRO_DEVICE_ID_JOYPAD_R2;
    if (!strcasecmp(v, "l2"))
        return 1 << RETRO_DEVICE_ID_JOYPAD_L2;
    if (!strcasecmp(v, "r3"))
        return 1 << RETRO_DEVICE_ID_JOYPAD_R3;
    if (!strcasecmp(v, "l3"))
        return 1 << RETRO_DEVICE_ID_JOYPAD_L3;
    if (!strcasecmp(v, "select+start") || !strcasecmp(v, "select_start") ||
        !strcasecmp(v, "start+select"))
        return (1 << RETRO_DEVICE_ID_JOYPAD_SELECT) |
               (1 << RETRO_DEVICE_ID_JOYPAD_START);
    return 0;
}

static int parse_ff_speed(const char *v)
{
    int n = v ? atoi(v) : 4;
    if (n <= 2)
        return 2;
    if (n <= 4)
        return 4;
    return 8;
}

static void update_options(void)
{
    const char *v;
    int gamma;

    v = get_option("openbor_analog");
    opt_analog = !v || strcmp(v, "disabled") != 0;

    v = get_option("openbor_rumble");
    if (v)
    {
        int enabled = strcmp(v, "disabled") != 0;
        if (opt_rumble && !enabled && have_rumble)
        {
            int port;
            for (port = 0; port < 4; port++)
            {
                rumble.set_rumble_state(port, RETRO_RUMBLE_STRONG, 0);
                rumble.set_rumble_state(port, RETRO_RUMBLE_WEAK, 0);
            }
        }
        opt_rumble = enabled;
    }

    v = get_option("openbor_gamma");
    gamma = v ? atoi(v) : 0;
    if (gamma < -255) gamma = -255;
    if (gamma > 255) gamma = 255;
    if (gamma != opt_gamma)
    {
        opt_gamma = gamma;
        build_gamma_lut(gamma);
    }

    v = get_option("openbor_fast_forward");
    opt_ff_button = parse_ff_button(v);
    v = get_option("openbor_fast_forward_mode");
    opt_ff_toggle = v && !strcasecmp(v, "toggle");
    v = get_option("openbor_fast_forward_speed");
    opt_ff_speed = parse_ff_speed(v);
    v = get_option("openbor_fast_forward_allow_automation");
    opt_ff_allow_automation = v && !strcasecmp(v, "enabled");
}

/* Applies the gamma option to a frame; returns the buffer to present. */
static const uint32_t *apply_gamma(const uint32_t *fb, int w, int h)
{
    size_t i, n = (size_t)w * h;

    if (!opt_gamma || !fb || n == 0)
        return fb;
    if (n > gamma_buffer_size)
    {
        uint32_t *b = (uint32_t *)realloc(gamma_buffer, n * sizeof(uint32_t));
        if (!b)
            return fb;
        gamma_buffer = b;
        gamma_buffer_size = n;
    }
    for (i = 0; i < n; i++)
    {
        uint32_t p = fb[i];
        gamma_buffer[i] = ((uint32_t)gamma_lut[(p >> 16) & 0xFF] << 16) |
                          ((uint32_t)gamma_lut[(p >> 8) & 0xFF] << 8) |
                          gamma_lut[p & 0xFF];
    }
    return gamma_buffer;
}

static void set_core_options(void)
{
    static char engine_values[1024];
    static struct retro_variable vars[10];
    int i;

    strcpy(engine_values, "Engine version (applies on next load); auto");
    for (i = NUM_ENGINES - 1; i >= 0; i--)
    {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "|%s", engines[i].name);
        strcat(engine_values, tmp);
    }
    vars[0].key = "openbor_engine";
    vars[0].value = engine_values;
    vars[1].key = "openbor_analog";
    vars[1].value = "Analog stick movement (left stick moves like the D-Pad); enabled|disabled";
    vars[2].key = "openbor_rumble";
    vars[2].value = "Rumble; enabled|disabled";
    vars[3].key = "openbor_gamma";
    vars[3].value = "Gamma (OpenBOR scale, 0 = off); 0|32|64|96|128|160|192|-192|-160|-128|-96|-64|-32";
    vars[4].key = "openbor_fast_forward";
    vars[4].value = "Fast-forward button (hold or toggle); disabled|R2|L2|R3|L3|Select+Start";
    vars[5].key = "openbor_fast_forward_mode";
    vars[5].value = "Fast-forward mode; hold|toggle";
    vars[6].key = "openbor_fast_forward_speed";
    vars[6].value = "Fast-forward speed; 4x|2x|8x";
    vars[7].key = "openbor_fast_forward_allow_automation";
    vars[7].value = "Fast-forward during capture/replay/netplay (automation); disabled|enabled";
    vars[8].key = "openbor_prefer_save_states";
    vars[8].value = "Prefer an engine with save states (engine version auto; saves are kept per engine); disabled|enabled";
    vars[9].key = NULL;
    vars[9].value = NULL;
    environ_cb(RETRO_ENVIRONMENT_SET_VARIABLES, vars);
}

/* ------------------------------------------------------------------------ */
/* libretro API                                                             */
/* ------------------------------------------------------------------------ */

RETRO_API void retro_set_environment(retro_environment_t cb)
{
    static const struct retro_controller_description port_desc[] = {
        { "RetroPad", RETRO_DEVICE_JOYPAD },
    };
    static const struct retro_controller_info ports[] = {
        { port_desc, 1 }, { port_desc, 1 }, { port_desc, 1 }, { port_desc, 1 },
        { NULL, 0 },
    };
    bool no_content = false;

    environ_cb = cb;
    cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_content);
    cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, (void *)ports);
    set_core_options();
}

RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb) { (void)cb; }
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { input_state_cb = cb; }

RETRO_API unsigned retro_api_version(void)
{
    return RETRO_API_VERSION;
}

RETRO_API void retro_init(void)
{
    struct retro_log_callback logging;
    struct retro_perf_callback perf;

    if (environ_cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging))
        log_cb = logging.log;
    if (environ_cb(RETRO_ENVIRONMENT_GET_PERF_INTERFACE, &perf))
        perf_get_time_usec = perf.get_time_usec;
    if (!environ_cb(RETRO_ENVIRONMENT_GET_CAN_DUPE, &can_dupe))
        can_dupe = false;
    have_rumble = environ_cb(RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE, &rumble) ? 1 : 0;
    have_bitmasks = environ_cb(RETRO_ENVIRONMENT_GET_INPUT_BITMASKS, NULL);
    core_ff_latched = core_ff_prev = core_ff_internal = 0;
    frontend_ff_active = netplay_active = 0;
    fb_saves_set_log(fb_saves_host_log);
    fb_saves_set_notice(fb_saves_host_notice);
    fb_state_arena_init();
}

RETRO_API void retro_deinit(void)
{
    log_cb = NULL;
    perf_get_time_usec = NULL;
    free(gamma_buffer);
    gamma_buffer = NULL;
    gamma_buffer_size = 0;
    have_rumble = 0;
    core_ff_latched = core_ff_prev = core_ff_internal = 0;
    frontend_ff_active = netplay_active = 0;
    fb_text_dump_close();
    fb_translation_clear();
    gameplay_options_set = 0;
    fb_saves_unbind();
    /* last: what was allocated for the engine goes with it */
    fb_state_arena_release();
}

RETRO_API void retro_get_system_info(struct retro_system_info *info)
{
    memset(info, 0, sizeof(*info));
    info->library_name     = "RomsetBOR";
#ifndef GIT_VERSION
#define GIT_VERSION ""
#endif
#ifndef OB_BUILD_FLAVOR
#define OB_BUILD_FLAVOR ""
#endif
    info->library_version  = "1.0 beta 9 multi-engine" OB_BUILD_FLAVOR GIT_VERSION;
    info->valid_extensions = "pak|zip";
    info->need_fullpath    = true;
    info->block_extract    = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info *info)
{
    memset(info, 0, sizeof(*info));
    info->geometry.base_width   = av_width;
    info->geometry.base_height  = av_height;
    info->geometry.max_width    = av_max_width;
    info->geometry.max_height   = av_max_height;
    info->geometry.aspect_ratio = (float)av_width / (float)av_height;
    info->timing.fps            = FPS;
    info->timing.sample_rate    = AUDIO_RATE;
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device)
{
    (void)port;
    (void)device;
}

RETRO_API void retro_reset(void)
{
    /* OpenBOR keeps a lot of global state that cannot be reinitialised
     * without restarting the process; reset is not supported. */
    show_message("RomsetBOR: reset is not supported, reload the content instead", 180);
}

static void set_input_descriptors(void)
{
#define DESC(p) \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Left" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Up" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Down" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Right" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_Y,      "Attack" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "Jump" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "Special" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X,      "Attack 2" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L,      "Attack 3" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R,      "Attack 4" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Start" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Menu / Back (Esc)" }, \
    { p, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R3,     "Screenshot" }, \
    { p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X, "Move (analog, if enabled)" }, \
    { p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y, "Move (analog, if enabled)" },
    struct retro_input_descriptor desc[] = {
        DESC(0) DESC(1) DESC(2) DESC(3)
        { 0, 0, 0, 0, NULL }
    };
#undef DESC
    environ_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, desc);
}

/* save_base: writable save directory (frontend/--save-dir), root_dir:
 * "<save base>/OpenBOR/".  The content folder is never used as a writable
 * fallback, so unpacked games stay read-only. */
static int compute_save_paths(char *save_base, char *root_dir)
{
    const char *base = NULL;

    if (!environ_cb(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &base) || !base || !base[0])
        if (!environ_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &base) || !base || !base[0])
            base = ".";

    snprintf(save_base, PATH_LEN, "%s", base);
    {
        size_t n = strlen(save_base);
        while (n > 1 && (save_base[n - 1] == '/' || save_base[n - 1] == '\\'))
            save_base[--n] = 0;
        if (!save_base[0])
            strcpy(save_base, ".");
    }
    snprintf(root_dir, PATH_LEN, "%.*s/OpenBOR/", PATH_LEN - 10, save_base);
    fb_trace("compute_paths: base='%s' root_dir='%s'", save_base, root_dir);
    make_dir_p(save_base);
    make_dir_p(root_dir);
    return 1;
}

/* The engine to use for build `id`: its WebM variant when the pak has
 * videos, the plain one otherwise (or whichever exists). */
static int engine_for_build(int id, int want_webm, int allow_extra)
{
    int i, found = -1;
    for (i = 0; i < NUM_ENGINES; i++)
        if (engines[i].id == id && (allow_extra || !engines[i].extra) &&
            engines[i].webm != ENGINE_VARIANT_LNS)
        {
            if (engines[i].webm == want_webm) return i;
            if (found < 0) found = i;
        }
    return found;
}

/* Does <root>/<build>/Saves hold progress for this game: a saved game, high
 * scores, script save, or a save state of a pak of this size? The .cfg file is
 * not counted: every launch writes it. */
static int has_progress(const char *root_dir, int build, const char *stem, uint64_t pak_size)
{
    static const char *const ext[] = { "sav", "hi", "scr" };
    char path[PATH_LEN * 2];
    unsigned char head[40];
    uint64_t size;
    FILE *f;
    size_t got;
    int i, k;

    for (i = 0; i < 3; i++)
    {
        snprintf(path, sizeof(path), "%s%d/Saves/%s.%s", root_dir, build, stem, ext[i]);
        if ((f = fopen(path, "rb")) != NULL)
        {
            fclose(f);
            return 1;
        }
    }
    for (i = 1; i <= FB_STATE_SLOTS; i++)
    {
        snprintf(path, sizeof(path), "%s%d/Saves/state_slot_%02d.rbst", root_dir, build, i);
        if ((f = fopen(path, "rb")) == NULL)
            continue;
        got = fread(head, 1, sizeof(head), f);
        fclose(f);
        if (got != sizeof(head))
            continue;
        /* slot files are not named after the game: compare the pak size in
         * the header (little endian, after magic, version, engine id, hash) */
        for (size = 0, k = 7; k >= 0; k--)
            size = (size << 8) | head[32 + k];
        if (size == pak_size && pak_size)
            return 1;
    }
    /* per-game slot folders, Saves/states/<name>-<key>/ */
    snprintf(path, sizeof(path), "%s%d/Saves/", root_dir, build);
    return fb_state_dirs_has_game(path, active_content_path);
}

/* The build of another engine that holds this game's progress while the tested
 * one holds none, 0 if there is no such case. Each engine build has its own
 * save folder, so switching would hide that progress. */
static int progress_elsewhere(const char *root_dir, const char *pak, int tested, uint64_t pak_size)
{
    const char *base = pak, *p;
    char stem[512];
    size_t len;
    int i;

    for (p = pak; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    len = strlen(base);
    if (len <= 4 || len - 4 >= sizeof(stem))
        return 0;
    /* the engine names its save files after the pak, without ".pak" */
    snprintf(stem, sizeof(stem), "%.*s", (int)(len - 4), base);
    if (has_progress(root_dir, engines[tested].id, stem, pak_size))
        return 0;
    for (i = 0; i < NUM_ENGINES; i++)
        if (engines[i].id != engines[tested].id &&
            (!i || engines[i - 1].id != engines[i].id) &&
            has_progress(root_dir, engines[i].id, stem, pak_size))
            return engines[i].id;
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Save-state engines ("save states question", docs/save-question.md)        */
/* ------------------------------------------------------------------------ */

static fb_save_question_fn save_question;
static fb_save_remembered_fn save_remembered;
static int remembered_failed;
static int known_game_from_file;    /* the match came from known_games.txt */
static int known_game_from_db;      /* the match came from the game database */

void fartsbor_set_save_question(fb_save_question_fn fn, fb_save_remembered_fn remembered)
{
    save_question = fn;
    save_remembered = remembered;
}

int fartsbor_remembered_engine_failed(void)
{
    return remembered_failed;
}

/* THE source of truth for "does this engine support save states": it asks the
 * engine itself, so an engine that gains them is picked up without a list.
 * start_engine() binds save states by the same test. */
static uint64_t path_hash_add(uint64_t h, const char *s)
{
    for (; s && *s; s++)
        h = (h ^ (unsigned char)*s) * 1099511628211ULL;
    return (h ^ '\n') * 1099511628211ULL;
}

static int engine_has_save_states(const ob_engine *e)
{
    void *lo = NULL, *hi = NULL;
    return e && e->api_version == OB_API_VERSION && e->state_region &&
           e->state_preserve && e->state_fixup &&
           e->state_region(0, &lo, &hi) && (char *)hi > (char *)lo;
}

int fartsbor_engine_has_save_states(const char *name)
{
    int i;
    for (i = 0; name && i < NUM_ENGINES; i++)
        if (!strcmp(engines[i].name, name))
            return engine_has_save_states(engines[i].get());
    return 0;
}

/* The engine to offer instead of `primary`, -1 when the question must not come
 * up. Only called when nothing explicit was chosen. */
static int save_state_alternative(int primary, const fb_content_result *content,
                                  const char *root_dir, const char *stem)
{
    ob_detect_hints hints;
    ob_detect_report *rep;
    sc_candidate cand[MAX_ENGINES];
    int ids[MAX_ENGINES], map[MAX_ENGINES], nids = 0, n = 0, i, v, pick = -1, mine = -1;
    int allow_extra = !ob_detect_get_legacy(), need_webm, fab_build;
    int any = 0;

    if (engine_has_save_states(engines[primary].get()))
        return -1;
    for (i = 0; i < NUM_ENGINES; i++)
        if ((allow_extra || !engines[i].extra) && engine_has_save_states(engines[i].get()))
            any = 1;
    if (!any)
        return -1;

    /* <game>.pak.ini or .anybor naming an engine is the user's choice */
    ob_detect_collect_hints(content->path, content->hint_path, &hints);
    if (hints.override_build)
        return -1;
    if (content->from_zip && content->content_hint[0])
    {
        ob_detect_collect_hints(content->content_hint, content->content_hint, &hints);
        if (hints.override_build)
            return -1;
    }

    for (i = 0; i < NUM_ENGINES; i++)
        if ((allow_extra || !engines[i].extra) && (!nids || ids[nids - 1] != engines[i].id))
            ids[nids++] = engines[i].id;
    rep = (ob_detect_report *)malloc(sizeof(*rep));
    if (!rep)
        return -1;
    /* no evidence, no question: unreadable or without any text to rate */
    if (!ob_detect_analyze_hints(content->path, content->hint_path,
                                 content->from_zip ? content->content_hint : NULL,
                                 ids, NULL, nids, rep) ||
        rep->error[0] || rep->text_files <= 0 || rep->tokens <= 0)
    {
        fb_trace("save question: no usable detection report (%s)", rep->error);
        free(rep);
        return -1;
    }

    need_webm = rep->webm_files > 0 || rep->fab_calls > 0;
    fab_build = rep->fab_calls > 0 ? 8025 : 0;
    /* one candidate per engine: both variants of a build share its rating */
    for (i = 0; i < NUM_ENGINES; i++)
    {
        if ((!allow_extra && engines[i].extra) || engines[i].webm == ENGINE_VARIANT_LNS)
            continue;
        memset(&cand[n], 0, sizeof(cand[n]));
        cand[n].build = engines[i].id;
        cand[n].webm = engines[i].webm;
        cand[n].save_states = engine_has_save_states(engines[i].get());
        cand[n].has_progress = has_progress(root_dir, engines[i].id, stem, content->size);
        /* a game without videos gets plain 8025, not 8025_webm */
        if (!need_webm && engines[i].webm && engine_for_build(engines[i].id, 0, allow_extra) != i)
            cand[n].save_states = 0;
        for (v = 0; v < rep->engine_count; v++)
            if (rep->engines[v].build == engines[i].id)
            {
                cand[n].analysed = 1;
                cand[n].unknown_count = rep->engines[v].unknown_count;
                cand[n].fatal_risk = rep->engines[v].fatal_risk;
                break;
            }
        if (i == primary)
            mine = n;
        map[n++] = i;
    }
    free(rep);
    if (mine >= 0)
        pick = sc_pick_alternative(cand, n, mine, need_webm, fab_build);
    if (pick < 0)
    {
        fb_trace("save question: no compatible save-state engine");
        return -1;
    }
    return map[pick];
}

/* The engine of a remembered answer, -1 if there is none that can be used.
 * It goes before the known-game table (and so before its saved-progress rule)
 * and detection, but never before an explicit choice of the user. */
static int remembered_engine(const fb_content_result *content, const char *save_base)
{
    ob_detect_hints hints;
    char name[32];
    int idx;

    (void)save_base;
    if (!save_remembered)
        return -1;
    ob_detect_collect_hints(content->path, content->hint_path, &hints);
    if (hints.override_build)
        return -1;
    if (content->from_zip && content->content_hint[0])
    {
        ob_detect_collect_hints(content->content_hint, content->content_hint, &hints);
        if (hints.override_build)
            return -1;
    }
    if (!save_remembered(content->is_folder ? NULL : content->path, content->hint_path,
                         name, sizeof(name)))
        return -1;
    idx = engine_by_name(name);
    if (idx < 0 || (ob_detect_get_legacy() && engines[idx].extra))
        return -1;
    return idx;
}

/* Returns the engine to try before `primary`, -1 to go on as chosen, -2 to stop
 * loading. */
static int save_state_engine(int primary, const fb_content_result *content,
                             const char *root_dir, const char *load_path)
{
    fb_save_question q;
    char stem[512];
    const char *base = ob_pak_basename(load_path);
    size_t len = strlen(base);
    int alt, i, answer;

    if (!save_question)
    {
        const char *v = get_option("openbor_prefer_save_states");
        if (!v || strcmp(v, "enabled"))
            return -1;
    }
    /* the engine names its save files after the pak, without the extension */
    snprintf(stem, sizeof(stem), "%.*s", (int)(len > 4 ? len - 4 : 0), base);
    alt = save_state_alternative(primary, content, root_dir, stem);
    if (alt < 0 || engine_used[alt])
        return -1;
    if (!save_question)
        return alt;

    memset(&q, 0, sizeof(q));
    q.pak_path = content->is_folder ? NULL : content->path;
    q.content_path = content->hint_path;
    q.engine = engines[primary].name;
    q.alternative = engines[alt].name;
    for (i = 0; i < NUM_ENGINES; i++)
    {
        if (!has_progress(root_dir, engines[i].id, stem, content->size))
            continue;
        if (engines[i].id == engines[primary].id)
            q.saves_engine = 1;
        else if (engines[i].id == engines[alt].id)
            q.saves_alternative = 1;
        else
            q.saves_other = engines[i].id;
    }
    answer = save_question(&q);
    fb_trace("save question: engine=%s alternative=%s answer=%d", q.engine, q.alternative, answer);
    return answer > 0 ? alt : (answer < 0 ? -2 : -1);
}

/* For --unlock-secrets: 2 = made for the Final Fight LNS fork (its scripts count
 * mode clears), 1 = another game whose tested title says LNS, 0 = neither.
 * Decided by content; the only name used is the existing FFLNS profile. */
static int unlock_lns_kind(const char *path, const char *hint_path, int is_folder,
                           const char *save_base)
{
    char list[PATH_LEN + 32];
    kg_match match;
    size_t i;

    if (active_profile == OB_PROFILE_FFLNS || ob_detect_is_lns(path, hint_path))
        return 2;
    if (is_folder)
        return 0;
    snprintf(list, sizeof(list), "%s/known_games.txt", save_base);
    memset(&match, 0, sizeof(match));
    if (kg_find_for_pak(path, list, &match) == KG_NONE)
        return 0;
    for (i = 0; match.title[i] && match.title[i + 1] && match.title[i + 2]; i++)
        if ((match.title[i] | 32) == 'l' && (match.title[i + 1] | 32) == 'n' &&
            (match.title[i + 2] | 32) == 's')
            return 1;
    return 0;
}

static void game_db_log(const char *line)
{
    core_log(RETRO_LOG_INFO, "%s\n", line ? line : "");
}

/* Engine index for a tested .pak (known_games.c, then game database), -1 to
 * go on to LNS/detection. The external list is <exe folder>/known_games.txt in
 * the standalone program (set by main.c) and <save folder>/known_games.txt
 * otherwise. romsetbor_gamedb.txt sits beside the program/core. */
static int known_game_engine(const char *pak, const char *save_base,
                             const char *root_dir, const char *save_pak, uint64_t pak_size)
{
    char list[PATH_LEN + 32];
    kg_match match;
    gdb_match db;
    int found, idx, other, from_db = 0;

    snprintf(list, sizeof(list), "%s/known_games.txt", save_base);
    known_game_from_file = 0;
    known_game_from_db = 0;
    found = kg_find_for_pak(pak, list, &match);
    if (found == KG_MATCH)
        known_game_from_file = match.from_file;
    if (found == KG_OVERRIDDEN)
    {
        core_log(RETRO_LOG_INFO, "Known game '%s': the per-game engine setting is used instead.\n", match.title);
        return -1;
    }
    if (found == KG_NONE)
    {
        ob_detect_hints hints;
        if (!kg_enabled())
            return -1;
        gdb_set_log(game_db_log);
        if (!gdb_lookup(pak, save_base, &db))
            return -1;
        memset(&match, 0, sizeof(match));
        snprintf(match.engine, sizeof(match.engine), "%s", db.engine);
        snprintf(match.title, sizeof(match.title), "%s", db.name);
        from_db = 1;
        ob_detect_collect_hints(pak, pak, &hints);
        if (hints.override_build)
        {
            core_log(RETRO_LOG_INFO, "Game database '%s': the per-game engine setting is used instead.\n",
                     match.title);
            return -1;
        }
    }
    idx = engine_by_name(match.engine);
    if (idx < 0 || (ob_detect_get_legacy() && engines[idx].extra))
    {
        if (from_db)
            core_log(RETRO_LOG_WARN, "Game database '%s' lists engine %s, which is not %s; detecting.\n",
                     match.title, match.engine, idx < 0 ? "in this build" : "used with auto-legacy");
        else
            core_log(RETRO_LOG_WARN, "Known game '%s' was tested with engine %s, which is not %s; detecting.\n",
                     match.title, match.engine, idx < 0 ? "in this build" : "used with auto-legacy");
        return -1;
    }
    other = progress_elsewhere(root_dir, save_pak, idx, pak_size);
    if (other)
    {
        if (from_db)
            core_log(RETRO_LOG_WARN, "Game database '%s' lists engine %s, but your saved progress is under engine %d; detecting as before. Choose engine %s to use the tested one.\n",
                     match.title, engines[idx].name, other, engines[idx].name);
        else
            core_log(RETRO_LOG_WARN, "Known game '%s' was tested with engine %s, but your saved progress is under engine %d; detecting as before. Choose engine %s to use the tested one.\n",
                     match.title, engines[idx].name, other, engines[idx].name);
        fb_trace("%s: saved progress is under engine %d, not %s; detecting",
                 from_db ? "game database" : "known game", other, engines[idx].name);
        return -1;
    }
    if (from_db)
    {
        known_game_from_db = 1;
        core_log(RETRO_LOG_INFO, "Game recognised: %s (game database, engine %s)\n",
                 match.title, engines[idx].name);
        return idx;
    }
    if (match.builtin_engine[0])
        core_log(RETRO_LOG_WARN, "known_games.txt says engine %s for '%s', the built-in table says %s; using known_games.txt. Delete that line if it is an old one.\n",
                 match.engine, match.title, match.builtin_engine);
    core_log(RETRO_LOG_INFO, "Known game '%s' (%s): tested engine %s.\n", match.title,
             match.from_file ? "known_games.txt" : "built-in table", engines[idx].name);
    return idx;
}

/* Starts engine `idx` and runs it until it has finished loading the game.
 * Returns 1 on success, 0 if the engine stopped (error message in last_error). */
static int start_engine(int idx, const char *pak, const char *root_dir, const char *paks_dir, int is_raw_folder)
{
    /* the LNS engine loads large rosters: same time limit as the FFLNS games */
    if (engines[idx].webm == ENGINE_VARIANT_LNS && active_profile == OB_PROFILE_NONE)
        active_profile = OB_PROFILE_FFLNS;
    static char engine_root[PATH_LEN + 32];
    unsigned t0;
    unsigned long switches = 0;

    fb_trace("start_engine: begin idx=%d name=%s pak='%s' root='%s' paks='%s'",
             idx, engines[idx].name, pak, root_dir, paks_dir);
    engine = engines[idx].get();
    engine_stage[0] = 0;
    fb_trace("start_engine: accessor=%p api_version=%u expected=%u",
             (void *)engine, engine->api_version, (unsigned)OB_API_VERSION);
    fb_trace("start_engine: features=0x%x get_state=%p set_settings=%p",
             engine->features, (void *)engine->get_state, (void *)engine->set_settings);
    if (engine->api_version != OB_API_VERSION)
    {
        core_log(RETRO_LOG_ERROR, "Engine %s: interface mismatch.\n", engines[idx].name);
        fb_trace("start_engine: interface mismatch");
        return 0;
    }
    engine_used[idx] = 1;
    fb_trace("start_engine: set_host begin");
    engine->set_host(&host);    fb_trace("start_engine: set_host done");

    if (gameplay_options_set)
    {
        ob_engine_settings settings;
        unsigned requested = 0;
        memset(&settings, 0, sizeof(settings));
        settings.api_version = OB_API_VERSION;
        settings.allow_cheats = gameplay_options.allow_cheats;
        settings.skip_intro = gameplay_options.skip_intro;
        settings.auto_start = gameplay_options.auto_start;
        settings.bot_mode = gameplay_options.bot_mode;
    settings.bot_mode = gameplay_options.bot_mode;
        settings.quick_exit = gameplay_options.quick_exit;
        settings.skip_outro = gameplay_options.skip_outro || gameplay_options.quick_exit;
        settings.skip_endings = gameplay_options.skip_endings;
        settings.cheat_lives = gameplay_options.cheat_lives;
        settings.cheat_credits = gameplay_options.cheat_credits;
        settings.cheat_health = gameplay_options.cheat_health;
        settings.cheat_onehit = gameplay_options.cheat_onehit;
        settings.cheat_ammo = gameplay_options.cheat_ammo;
        settings.unlock_secrets = gameplay_options.unlock_secrets;
        settings.lns_game = unlock_lns_game;
    settings.lns_game = unlock_lns_game;
        settings.compat_profile = active_profile;
        settings.force_gameover = &host_force_gameover_request;
        settings.capture_mode = gameplay_options.capture_mode;
        snprintf(settings.start_as, sizeof(settings.start_as), "%s", gameplay_options.start_as);
        snprintf(settings.cheat_status, sizeof(settings.cheat_status), "%s", gameplay_options.cheat_status);

        if (settings.allow_cheats) requested |= OB_FEATURE_CHEATS;
        if (settings.skip_intro) requested |= OB_FEATURE_SKIP_INTRO;
        if (settings.auto_start) requested |= OB_FEATURE_AUTO_START;
        if (settings.skip_outro) requested |= OB_FEATURE_SKIP_OUTRO;
        if (settings.skip_endings) requested |= OB_FEATURE_SKIP_ENDINGS;
        if (settings.cheat_lives || settings.cheat_credits || settings.cheat_health || settings.cheat_onehit ||
            settings.cheat_ammo)
            requested |= OB_FEATURE_DIRECT_CHEATS;
        if (settings.unlock_secrets) requested |= OB_FEATURE_UNLOCK_SECRETS;
        if (settings.start_as[0]) requested |= OB_FEATURE_START_AS;
        if (translation_path[0]) requested |= OB_FEATURE_TRANSLATION;

        if (engine->set_settings)
            engine->set_settings(&settings);
        else if (requested)
            core_log(RETRO_LOG_WARN, "Engine %s: gameplay options are not available.\n",
                     engine->id);
        else
            requested = 0;

        if (engine->set_settings && requested && (engine->features & requested) != requested)
        {
            unsigned missing = requested & ~engine->features;
            core_log(RETRO_LOG_WARN,
                     "Engine %s: option not available in this build (%s%s%s%s%s%s%s%s%s)\n",
                     engine->id,
                     (missing & OB_FEATURE_CHEATS) ? "cheats " : "",
                     (missing & OB_FEATURE_SKIP_INTRO) ? "skip-intro " : "",
                     (missing & OB_FEATURE_AUTO_START) ? "auto-start " : "",
                     (missing & OB_FEATURE_TRANSLATION) ? "translation " : "",
                     (missing & OB_FEATURE_SKIP_ENDINGS) ? "skip-endings " : "",
                     (missing & OB_FEATURE_SKIP_OUTRO) ? "skip-outro " : "",
                     (missing & OB_FEATURE_DIRECT_CHEATS) ? "direct-cheats " : "",
                     (missing & OB_FEATURE_UNLOCK_SECRETS) ? "unlock-secrets " : "",
                     (missing & OB_FEATURE_START_AS) ? "start-as " : "");
        }
    }
    else if (active_profile != OB_PROFILE_NONE && engine->set_settings)
    {
        /* A normal Play launch has no gameplay options, but the per-game profile still
         * has to reach the engine (for example FFLNS deferred model loading). */
        ob_engine_settings settings;
        memset(&settings, 0, sizeof(settings));
        settings.api_version = OB_API_VERSION;
        settings.compat_profile = active_profile;
        settings.force_gameover = &host_force_gameover_request;
        engine->set_settings(&settings);
    }
    if (!gameplay_options_set)
        runtime_cheat_mask = test_cheat_mask_from_env();
    apply_runtime_cheats_to_engine();

    /* Each engine version gets its own data directory: the settings, high
     * score and save game files are raw structures whose layout differs
     * between versions (the same for a build and its WebM variant). */
    snprintf(engine_root, sizeof(engine_root), "%s%d/", root_dir, engines[idx].id);
    fb_trace("start_engine: make_dir '%s'", engine_root);
    make_dir(engine_root);
    fb_saves_bind(engine->id, engine_root, active_content_path,
                  active_content_is_folder, active_content_from_zip);
    fb_trace("start_engine: set_paths begin");
    if (!engine->set_paths(pak, engine_root, paks_dir))
    {
        snprintf(last_error, sizeof(last_error), "Path too long for the OpenBOR engine: %s", pak);
        fb_trace("start_engine: set_paths FAILED (path too long)");
        fb_saves_unbind();
        return 0;
    }
    fb_trace("start_engine: content is %s", is_raw_folder ? "unpacked folder (read-only)" : "packed pak");
    fb_trace("start_engine: set_paths done");

    core_log(RETRO_LOG_INFO, "Starting engine %s (%s)\n", engine->id, engine->name);
    fb_trace("start_engine: starting engine %s (%s)", engine->id, engine->name);

    last_error[0] = 0;
    mode_known = 0;
    av_width = 320; av_height = 240;
    av_max_width = 320; av_max_height = 240;
    frame_count = 0;
    virtual_usec = 0;
    engine_state = ENGINE_RUNNING;
    loading = 1;

    fb_trace("start_engine: co_create begin stack=%d", ENGINE_STACK);
    fb_state_arena_stack_request(ENGINE_STACK);
    engine_thread = co_create(ENGINE_STACK, engine_entry);
    fb_state_arena_stack_release();
    fb_trace("start_engine: co_create done thread=%p", (void *)engine_thread);
    if (!engine_thread)
    {
        snprintf(last_error, sizeof(last_error), "Unable to create the engine thread");
        engine_state = ENGINE_NONE;
        loading = 0;
        fb_trace("start_engine: co_create FAILED");
        return 0;
    }

    /* Run startup() to completion here so that compatibility errors (unknown
     * commands, script errors...) are caught while another engine can still
     * be tried. Loading-screen frames are not presented. */
    t0 = host_realtime_ms();
    while (engine_state == ENGINE_RUNNING && !engine->startup_done())
    {
        frame_ready = 0;
        switches++;
        if (switches <= 200 || switches % 600 == 0)
            fb_trace("start_engine: co_switch->engine #%lu (state=%d loading=%d)", switches, engine_state, loading);
        fb_state_arena_enter_engine();
        co_switch(engine_thread);
        fb_state_arena_leave_engine();
        if (switches <= 200 || switches % 600 == 0)
            fb_trace("start_engine: co_switch<-engine #%lu (state=%d startup_done=%d timeout=%ums)",
                     switches, engine_state, engine->startup_done(), host_realtime_ms() - t0);
        if (host_realtime_ms() - t0 > (active_profile == OB_PROFILE_FFLNS ? 3600000u : 300000u))
        {
            snprintf(last_error, sizeof(last_error), "The game took too long to load");
            fb_trace("start_engine: TIMEOUT after %lu switches", switches);
            break;
        }
    }
    loading = 0;
    fb_trace("start_engine: startup loop ended after %lu switches state=%d startup_done=%d",
             switches, engine_state, engine->startup_done());

    if (engine_state != ENGINE_RUNNING || !engine->startup_done())
    {
        if (!last_error[0])
            snprintf(last_error, sizeof(last_error), "engine stopped while loading (status %d)", engine_exit_status);
        fb_trace("start_engine: FAILED: %s", last_error);
        if (engine_state == ENGINE_RUNNING)
        {
            /* timed out: make it release what it can */
            unloading = 1;
            fb_trace("start_engine: timeout cleanup co_switch->engine");
            fb_state_arena_enter_engine();
            co_switch(engine_thread);
            fb_state_arena_leave_engine();
            fb_trace("start_engine: timeout cleanup co_switch<-engine");
            unloading = 0;
        }
        co_delete(engine_thread);
        engine_thread = NULL;
        engine->video_free();
        engine_state = ENGINE_NONE;
        fb_saves_unbind();
        return 0;
    }
    fb_trace("start_engine: success");
    {
        char state_saves[PATH_LEN + 64];
        snprintf(state_saves, sizeof(state_saves), "%sSaves/", engine_root);
        if (engine_has_save_states(engine) &&
            fb_state_bind(engine->id, state_saves, active_pak_path, active_pak_hash, active_pak_size,
                          host_state_region, host_state_preserve, host_state_fixup,
                          engine_thread, fb_state_arena_stack_total(), host_state_block_reason,
                          host_state_clock_get, host_state_clock_set))
        {
            fb_state_set_video_hooks(engine->state_suspend, engine->state_looping_video);
            fb_state_set_content_source(active_pak_path, active_content_path,
                                        active_content_is_folder, active_content_from_zip);
            fb_trace("save states: available (engine=%s heap=%llu)", engine->id,
                     (unsigned long long)fb_state_arena_heap_used());
        }
        else
            fb_trace("save states: unavailable for engine %s", engine->id);
    }
    return 1;
}

/* What the frontend is told about save states, once a game is running. */
static void setup_serialization(const char *content_path, const char *load_path,
                                const char *root_dir, const char *paks_dir)
{
    uint64_t quirks = RETRO_SERIALIZATION_QUIRK_ENDIAN_DEPENDENT |
                      RETRO_SERIALIZATION_QUIRK_PLATFORM_DEPENDENT;
    uint64_t h = 1469598103934665603ULL;

    h = path_hash_add(h, content_path);
    h = path_hash_add(h, load_path);
    h = path_hash_add(h, root_dir);
    h = path_hash_add(h, paks_dir);
    fb_state_mem_set_paths(h);

    serialize_size = fb_state_mem_size();
    serialize_burst = 0;
    serialize_last_run = 0;
    state_loaded = 0;
    state_last_msg[0] = 0;
    if (!serialize_size)
    {
        core_log(RETRO_LOG_INFO, "Save states are not available in this run.\n");
        return;
    }
    /* A core that could not get its usual address may be somewhere else
     * every time: its states are only good until it is closed. */
    if (fb_module_base() != FB_CORE_BASE)
        quirks |= RETRO_SERIALIZATION_QUIRK_SINGLE_SESSION;
    environ_cb(RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS, &quirks);
    core_log(RETRO_LOG_INFO, "Save states: %u MB each, core at 0x%llx%s.\n",
             (unsigned)(serialize_size >> 20), (unsigned long long)fb_module_base(),
             (quirks & RETRO_SERIALIZATION_QUIRK_SINGLE_SESSION) ? " (this session only)" : "");
}

RETRO_API bool retro_load_game(const struct retro_game_info *game)
{
    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_XRGB8888;
    static char save_base[PATH_LEN], root_dir[PATH_LEN], paks_dir[PATH_LEN];
    int order[MAX_ENGINES], cand[MAX_ENGINES], ncand = 0, n = 0, i, forced, first = -1;
    int known = -1, known_failed = 0, save_asked = 0, remembered = -1;
    int forced_by_content = -1;
    const char *why = "detected";
    ob_detect_result det;
    char msg[600], tag[32];
    const char *load_path = game ? game->path : NULL;
    const char *tag_path = NULL;
    fb_pak_prepare_result prep;
    fb_content_result content;

    if (!game || !game->path || NUM_ENGINES == 0)
        return false;

    fb_state_unbind();
    fb_saves_unbind();
    serialize_size = 0;
    fb_trace("retro_load_game: begin path='%s' num_engines=%d", game->path, NUM_ENGINES);
    active_profile = ob_profile_for_path(game->path);
    if (active_profile != OB_PROFILE_NONE)
        fb_trace("retro_load_game: compatibility profile %d for '%s'", active_profile, game->path);
    if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt))
    {
        core_log(RETRO_LOG_ERROR, "XRGB8888 is not supported by the frontend.\n");
        fb_trace("retro_load_game: SET_PIXEL_FORMAT refused");
        return false;
    }
    fb_trace("retro_load_game: pixel format OK");

    compute_save_paths(save_base, root_dir);
    fb_licenses_ensure_file(save_base);
    if (!fb_content_resolve(game->path, root_dir, &content))
    {
        core_log(RETRO_LOG_ERROR, "Content resolution failed: %s\n", content.error);
        fb_trace("retro_load_game: content resolution failed: %s", content.error);
        snprintf(msg, sizeof(msg), "RomsetBOR: %s", content.error[0] ? content.error : "cannot read game content");
        show_message(msg, 600);
        return false;
    }
    snprintf(paks_dir, sizeof(paks_dir), "%s", content.paks_dir);
    fb_trace("retro_load_game: content '%s' -> path='%s' pak='%s' paks='%s' folder=%d zip=%d hash=%016llx size=%llu",
             game->path, content.path, content.pak_path, content.paks_dir,
             content.is_folder, content.from_zip,
             (unsigned long long)content.hash, (unsigned long long)content.size);
    if (content.from_zip)
        core_log(RETRO_LOG_INFO, "ZIP extracted to private cache: %s\n", content.cache_dir);
    else if (content.is_folder)
        core_log(RETRO_LOG_INFO, "Using unpacked game folder (read-only): %s\n", content.path);
    snprintf(active_pak_path, sizeof(active_pak_path), "%s", content.hint_path);
    snprintf(active_content_path, sizeof(active_content_path), "%s", content.path);
    active_content_is_folder = content.is_folder;
    active_content_from_zip = content.from_zip;
    active_pak_hash = content.hash;
    active_pak_size = content.size;
    fb_state_set_content_source(active_pak_path, active_content_path,
                                active_content_is_folder, active_content_from_zip);

    {
        char gi_dir[2048], gi_key[1200], gi_full[2048];
        if (!getenv("ROMSETBOR_GAMEINFO_DIR") &&
            gi_find_info_dir(NULL, NULL, gi_dir, sizeof(gi_dir)))
            set_host_env("ROMSETBOR_GAMEINFO_DIR", gi_dir);
        gi_full[0] = 0;
#ifdef _WIN32
        if (!_fullpath(gi_full, content.hint_path, (int)sizeof(gi_full)))
            snprintf(gi_full, sizeof(gi_full), "%s", content.hint_path);
#else
        snprintf(gi_full, sizeof(gi_full), "%s", content.hint_path);
#endif
        gi_slugify(gi_full, gi_key, sizeof(gi_key));
        if (gi_key[0])
            set_host_env("ROMSETBOR_GAME_KEY", gi_key);
    }

    load_path = content.path;
    if (!content.is_folder)
    {
        if (!fb_pak_prepare(content.path, root_dir, &prep))
        {
            core_log(RETRO_LOG_ERROR, "Pak preparation failed: %s\n", prep.message);
            fb_trace("retro_load_game: pak preparation failed: %s", prep.message);
            snprintf(msg, sizeof(msg), "RomsetBOR: %s", prep.message);
            show_message(msg, 600);
            return false;
        }
        if (prep.prepared)
        {
            load_path = prep.path;
            core_log(RETRO_LOG_INFO, "%s: %s\n", prep.message, prep.path);
            fb_trace("retro_load_game: prepared pak '%s' -> '%s'", content.path, prep.path);
            snprintf(msg, sizeof(msg), "RomsetBOR: %s", prep.message);
            show_message(msg, 240);
        }
        else
        {
            load_path = content.path;
        }
    }
    else
    {
        /* The engine receives a synthetic .pak display/save name; the actual
         * game files are resolved from paks_dir (the unpacked game root). */
        load_path = content.pak_path;
    }
    fb_trace("retro_load_game: set_input_descriptors");
    set_input_descriptors();
    fb_trace("retro_load_game: update_options");
    update_options();
    main_thread = co_active();
    unloading = 0;
    shutdown_requested = 0;

    /* 1. "Engine version" core option, 2. engine tag in the original input
     * name (zip/folder/pak) or resolved name, see pak_tag.h. 3. Auto-
     * detection (with outer and content hints), then other engines. */
    forced = option_engine();
    fb_trace("retro_load_game: option_engine=%d", forced);
    if (forced >= 0)
        core_log(RETRO_LOG_INFO, "Engine %s selected in the core options.\n", engines[forced].name);
    else
    {
        if (ob_pak_find_tag(game->path, tag, sizeof(tag), NULL))
            tag_path = game->path;
        else if (ob_pak_find_tag(content.path, tag, sizeof(tag), NULL))
            tag_path = content.path;
        else if (ob_pak_find_tag(load_path, tag, sizeof(tag), NULL))
            tag_path = load_path;
        if (tag_path)
        {
            forced = engine_by_name(tag);
            fb_trace("retro_load_game: file name tag '%s' from '%s' -> engine %d",
                     tag, tag_path, forced);
            if (forced >= 0)
                core_log(RETRO_LOG_INFO, "Engine %s selected by the file name tag.\n", engines[forced].name);
            else
            {
                core_log(RETRO_LOG_WARN, "Engine '%s' of the file name tag is not in this core, detecting.\n", tag);
                snprintf(msg, sizeof(msg), "RomsetBOR: engine %s is not in this core, detecting", tag);
                show_message(msg, 300);
            }
        }
    }

    /* Known-game table: after every explicit choice, before detection. */
    if (forced >= 0)
        why = tag_path ? "user: file name tag" : "user: engine option";
    else if ((remembered_failed = 0, remembered = remembered_engine(&content, save_base)) >= 0)
        core_log(RETRO_LOG_INFO, "Engine %s: your remembered save-states answer.\n", engines[remembered].name);
    else if (!content.is_folder && !content.from_zip)
        known = known_game_engine(content.path, save_base, root_dir, load_path, content.size);

    /* LNS games not in the table: recognised by their content. An engine=
     * file next to the game and --auto-legacy come first. */
    if (forced < 0 && remembered < 0 && known < 0 && !ob_detect_get_legacy() &&
        (i = engine_by_name("6330-LNS")) >= 0 && ob_detect_is_lns(content.path, content.hint_path))
    {
        forced_by_content = i;
        core_log(RETRO_LOG_INFO, "This game uses LNS model commands.\n");
    }

choose_engine:
    unlock_lns_game = 0;
    if (gameplay_options_set && gameplay_options.unlock_secrets)
    {
        unlock_lns_game = unlock_lns_kind(content.path, content.hint_path, content.is_folder, save_base);
        fb_trace("retro_load_game: unlock-secrets LNS kind %d", unlock_lns_game);
    }
    if (forced >= 0)
        order[n++] = forced;
    else if (remembered >= 0)
    {
        why = "remembered answer";
        order[n++] = remembered;
    }
    else if (known >= 0)
    {
        why = known_game_from_db ? "game database" : "known game";
        order[n++] = known;
    }
    else if (forced_by_content >= 0)
    {
        why = "LNS game content";
        order[n++] = forced_by_content;
    }
    else
    {
        why = "detected";
        int ids[MAX_ENGINES], nids = 0;
        int allow_extra = !ob_detect_get_legacy();
        const char *detect_path = content.is_folder ? content.path : content.path;
        const char *hint_path = content.from_zip ? content.hint_path : content.hint_path;
        const char *extra_hint = content.from_zip ? content.content_hint : NULL;
        /* one engine per upstream build, oldest first. Extra engines are
         * considered by the new score; --auto-legacy keeps the old policy
         * where only the main engines were auto-detected. */
        for (i = 0; i < NUM_ENGINES; i++)
            if ((allow_extra || !engines[i].extra) &&
                (!nids || ids[nids - 1] != engines[i].id))
                ids[nids++] = engines[i].id;
        fb_trace("retro_load_game: detect begin (%d builds, extra=%d) path='%s' hint='%s' extra='%s'",
                 nids, allow_extra, detect_path, hint_path, extra_hint ? extra_hint : "-");
        ob_detect_version_hints(detect_path, hint_path, extra_hint, ids, nids, &det);
        fb_trace("retro_load_game: detect done version=%d webm=%d fab=%d reason='%s'",
                 det.version, det.webm_files, det.fab_calls, det.reason);
        for (ncand = 0; ncand < nids; ncand++)
            cand[ncand] = engine_for_build(ids[ncand], det.webm_files > 0 || det.fab_calls > 0,
                                           allow_extra);
        for (i = 0; i < ncand; i++)
            if (ids[i] == det.version) first = i;
        if (ncand == 0)
        {
            show_message("RomsetBOR: no engine could load this game", 600);
            fb_trace("retro_load_game: FAILED, no engine candidates");
            engine = NULL;
            return false;
        }
        if (first < 0) first = ncand - 1;
        core_log(RETRO_LOG_INFO, "Auto-detected engine %s (%s%s).\n", engines[cand[first]].name, det.reason,
                 engines[cand[first]].webm ? (det.fab_calls > 0 ? "; FAB extensions" : "; the pak has WebM videos") : "");
        fb_trace("retro_load_game: chosen candidate %d -> engine %s", first, engines[cand[first]].name);
        order[n++] = cand[first];
        /* Fall back to the main engines only: extra builds are selected by
         * detection, never used as a blind fallback. */
        for (i = first + 1; i < ncand; i++)
            if (!engines[cand[i]].extra) order[n++] = cand[i];
        for (i = first - 1; i >= 0; i--)
            if (!engines[cand[i]].extra) order[n++] = cand[i];
    }

    /* Save states: only for an automatic choice (no core option / --engine /
     * engine= / file name tag / per-game file / known_games.txt entry), and only
     * once per load. The chosen engine stays next in line if the other one
     * cannot load the game. */
    if (!save_asked && remembered < 0 && forced < 0 && forced_by_content < 0 && !tag_path && !(known >= 0 && known_game_from_file))
    {
        int alt = save_state_engine(order[0], &content, root_dir, load_path);
        if (alt == -2)
        {
            fb_trace("retro_load_game: stopped at the save states question");
            engine = NULL;
            return false;
        }
        if (alt >= 0)
        {
            int j, k = 1;
            int rest[MAX_ENGINES];
            memcpy(rest, order, (size_t)n * sizeof(rest[0]));
            order[0] = alt;
            for (j = 0; j < n && k < MAX_ENGINES; j++)
                if (rest[j] != alt)
                    order[k++] = rest[j];
            n = k;
            why = "save states";
        }
    }
    save_asked = 1;

    msg[0] = 0;
    core_log(RETRO_LOG_INFO, "Engine choice: %s (%s).\n", engines[order[0]].name, why);
    fb_trace("retro_load_game: engine choice %s (%s)", engines[order[0]].name, why);
    fb_trace("retro_load_game: trying %d engine(s), first=%s", n, engines[order[0]].name);
    for (i = 0; i < n; i++)
    {
        int idx = order[i];
        fb_trace("retro_load_game: candidate %d/%d engine=%s used=%d", i + 1, n, engines[idx].name, engine_used[idx]);
        if (engine_used[idx])
        {
            core_log(RETRO_LOG_WARN, "Engine %s was already used in this session; restart the core to use it again.\n", engines[idx].name);
            continue;
        }
        if (start_engine(idx, load_path, root_dir, paks_dir, content.is_folder))
        {
            setup_serialization(content.path, load_path, root_dir, paks_dir);
            if (i > 0 || known_failed)
            {
                snprintf(msg, sizeof(msg), "RomsetBOR: using engine %s", engine->id);
                show_message(msg, 240);
            }
            fb_trace("retro_load_game: success with engine %s", engine->id);
            return true;
        }
        core_log(RETRO_LOG_WARN, "Engine %s could not load the game: %s\n", engines[idx].name, last_error);
        fb_trace("retro_load_game: engine %s failed: %s", engines[idx].name, last_error);
        snprintf(msg, sizeof(msg), "RomsetBOR %s: %s", engines[idx].name, last_error);
    }

    if (remembered >= 0)
    {
        /* carry on as if never answered, without asking again */
        core_log(RETRO_LOG_WARN, "The remembered engine could not load the game; choosing automatically.\n");
        remembered = -1;
        remembered_failed = 1;
        known_failed = 1;
        n = 0;
        if (!content.is_folder && !content.from_zip)
            known = known_game_engine(content.path, save_base, root_dir, load_path, content.size);
        goto choose_engine;
    }
    if (known >= 0)
    {
        /* The tested engine failed here: carry on exactly as without a table. */
        if (known_game_from_db)
            core_log(RETRO_LOG_WARN, "The game-database engine could not load the game; detecting.\n");
        else
            core_log(RETRO_LOG_WARN, "The known-game engine could not load the game; detecting.\n");
        known = -1;
        known_game_from_db = 0;
        known_failed = 1;
        n = 0;
        goto choose_engine;
    }

    if (forced_by_content >= 0)
    {
        core_log(RETRO_LOG_WARN, "The LNS engine could not load the game; detecting.\n");
        forced_by_content = -1;
        known_failed = 1;
        n = 0;
        goto choose_engine;
    }

    show_message(msg[0] ? msg : "RomsetBOR: no engine could load this game", 600);
    fb_trace("retro_load_game: FAILED, no engine could load the game");
    engine = NULL;
    return false;
}

RETRO_API bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t num)
{
    (void)type; (void)info; (void)num;
    return false;
}

RETRO_API void retro_unload_game(void)
{
    fb_trace("retro_unload_game: begin state=%d", engine_state);
    if (engine_thread)
    {
        if (engine_state == ENGINE_RUNNING)
        {
            /* Let the engine save its settings and free everything. */
            unloading = 1;
            fb_trace("retro_unload_game: co_switch->engine (shutdown)");
            fb_state_arena_enter_engine();
            co_switch(engine_thread);
            fb_state_arena_leave_engine();
            fb_trace("retro_unload_game: co_switch<-engine");
        }
        co_delete(engine_thread);
        engine_thread = NULL;
    }
    engine_state = ENGINE_EXITED;
    if (engine)
        engine->video_free();
    engine = NULL;
    fb_state_unbind();
    fb_saves_unbind();
    serialize_size = 0;
    fb_text_dump_flush();
    fb_trace("retro_unload_game: done");
}

static void poll_input(void)
{
    int port;
    input_poll_cb();

    for (port = 0; port < 4; port++)
    {
        uint32_t buttons = 0;
        unsigned id;

        if (have_bitmasks)
            buttons = (uint16_t)input_state_cb(port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK);
        else
            for (id = 0; id < 16; id++)
                if (input_state_cb(port, RETRO_DEVICE_JOYPAD, 0, id))
                    buttons |= 1u << id;

        if (opt_analog)
        {
            const int threshold = 0x4000;
            int ax = input_state_cb(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X);
            int ay = input_state_cb(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y);
            if (ax <= -threshold) buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
            if (ax >=  threshold) buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
            if (ay <= -threshold) buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
            if (ay >=  threshold) buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
        }

        polled_buttons[port] = buttons;
        if (engine && engine->set_pad)
            engine->set_pad(port, buttons);
    }
}

static void output_audio(int muted)
{
    size_t frames;

    audio_frac += (double)AUDIO_RATE / FPS;
    frames = (size_t)audio_frac;
    audio_frac -= frames;
    if (frames > sizeof(audio_buffer) / (2 * sizeof(int16_t)))
        frames = sizeof(audio_buffer) / (2 * sizeof(int16_t));

    if (muted || engine_state != ENGINE_RUNNING || !engine->mix_audio(audio_buffer, (int)frames))
        memset(audio_buffer, 0, frames * 2 * sizeof(int16_t));

    audio_batch_cb(audio_buffer, frames);
}

static int engine_replay_active(void)
{
    fb_capture_info info;
    if (!engine || engine_state != ENGINE_RUNNING || !engine->get_capture_info)
        return 0;
    if (!engine->get_capture_info(&info))
        return 0;
    return info.replay_active;
}

/* Core-side fast-forward: a libretro gamepad button (core option) drives
 * extra engine ticks per retro_run(), muted audio and an on-screen message.
 * If the frontend itself is fast-forwarding (RetroArch Tab / GET_FASTFORWARDING)
 * the core runs exactly one tick per call and leaves pacing/audio to it. */
static void update_fast_forward(unsigned long runs)
{
    uint32_t buttons;
    int held = 0;
    int allowed = 1;
    int was_internal = core_ff_internal;
    static int last_frontend_ff = 0;
    static int blocked_logged;

    frontend_ff_active = 0;
    {
        bool ff = false;
        if (environ_cb && environ_cb(RETRO_ENVIRONMENT_GET_FASTFORWARDING, &ff))
            frontend_ff_active = ff ? 1 : 0;
    }
    if (frontend_ff_active != last_frontend_ff)
    {
        last_frontend_ff = frontend_ff_active;
        core_log(RETRO_LOG_INFO, "Fast-forward: frontend %s (core stays at 1x per call)\n",
                 frontend_ff_active ? "active" : "inactive");
    }

    buttons = polled_buttons[0] | polled_buttons[1] |
              polled_buttons[2] | polled_buttons[3];
    if (opt_ff_button && (buttons & (uint32_t)opt_ff_button) == (uint32_t)opt_ff_button)
        held = 1;

    if (opt_ff_button)
    {
        if (opt_ff_toggle)
        {
            if (held && !core_ff_prev)
                core_ff_latched = !core_ff_latched;
        }
        else
            core_ff_latched = held;
    }
    else
        core_ff_latched = 0;
    core_ff_prev = held;

    if (core_ff_latched && !opt_ff_allow_automation)
    {
        unsigned netplay_index = 0;
        if (environ_cb && environ_cb(RETRO_ENVIRONMENT_GET_NETPLAY_CLIENT_INDEX, &netplay_index))
        {
            netplay_active = 1;
            allowed = 0;
        }
        else
            netplay_active = 0;
        if (allowed && gameplay_options_set && gameplay_options.capture_mode)
            allowed = 0;
        if (allowed && engine_replay_active())
            allowed = 0;
    }
    if (!allowed)
    {
        if (core_ff_latched && !blocked_logged)
        {
            blocked_logged = 1;
            core_log(RETRO_LOG_INFO, "Fast-forward disabled (%s; use openbor_fast_forward_allow_automation=enabled to override)\n",
                     netplay_active ? "netplay" : "capture/replay");
        }
        core_ff_latched = 0;
    }
    else if (!core_ff_latched)
        blocked_logged = 0;

    core_ff_internal = (core_ff_latched && !frontend_ff_active) ? 1 : 0;
    if (core_ff_internal != was_internal)
    {
        if (core_ff_internal)
        {
            snprintf(core_ff_last_msg, sizeof(core_ff_last_msg), "\xE2\x96\xB6\xE2\x96\xB6 %dx", opt_ff_speed);
            core_ff_start_frame = frame_count;
            core_ff_start_calls = runs;
            core_ff_msg_calls = runs;
            show_message(core_ff_last_msg, 60);
            core_log(RETRO_LOG_INFO, "Fast-forward: on %dx (%s) frame_count=%llu retro_run=%lu\n",
                     opt_ff_speed, opt_ff_toggle ? "toggle" : "hold",
                     (unsigned long long)core_ff_start_frame, runs);
            fb_trace("core fast-forward: on speed=%dx mode=%s frame_count=%llu retro_run=%lu",
                     opt_ff_speed, opt_ff_toggle ? "toggle" : "hold",
                     (unsigned long long)core_ff_start_frame, runs);
        }
        else
        {
            core_log(RETRO_LOG_INFO, "Fast-forward: off frame_count=%llu retro_run=%lu (advanced %llu engine frames in %lu calls)\n",
                     (unsigned long long)frame_count, runs,
                     (unsigned long long)(frame_count - core_ff_start_frame),
                     runs - core_ff_start_calls);
            fb_trace("core fast-forward: off frame_count=%llu retro_run=%lu",
                     (unsigned long long)frame_count, runs);
        }
    }
    if (core_ff_internal)
    {
        if (runs - core_ff_msg_calls >= 30)
        {
            core_ff_msg_calls = runs;
            show_message(core_ff_last_msg, 60);
        }
    }
}

RETRO_API void retro_run(void)
{
    const uint32_t *fb = NULL;
    int fbw = 0, fbh = 0;
    int ticks = 1;
    int i;
    static unsigned long runs;

    runs++;
    run_count++;
    if (runs <= 5 || runs % 600 == 0)
        fb_trace("retro_run #%lu: begin state=%d", runs, engine_state);

    {
        bool updated = false;
        if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated)
            update_options();
    }

    poll_input();
    update_fast_forward(runs);
    if (core_ff_internal && !frontend_ff_active)
    {
        ticks = opt_ff_speed;
        if (ticks < 1)
            ticks = 1;
    }

    if (engine_state == ENGINE_RUNNING)
    {
        for (i = 0; i < ticks && engine_state == ENGINE_RUNNING; i++)
        {
            unsigned before = (unsigned)(virtual_usec / 1000);

            advance_virtual_clock();
            engine->tick_rumble((unsigned)(virtual_usec / 1000) - before);

            frame_ready = 0;
            if (runs <= 5 || (runs % 600 == 0 && i == 0))
                fb_trace("retro_run #%lu: co_switch->engine (tick %d/%d)", runs, i + 1, ticks);
            fb_state_arena_enter_engine();
            co_switch(engine_thread);
            fb_state_arena_leave_engine();
            if (runs <= 5 || (runs % 600 == 0 && i == ticks - 1))
                fb_trace("retro_run #%lu: co_switch<-engine state=%d frame_ready=%d", runs, engine_state, frame_ready);
        }
    }
    else
    {
        frame_ready = 0;
    }

    if (engine_state == ENGINE_EXITED && !shutdown_requested)
    {
        shutdown_requested = 1;
        core_log(RETRO_LOG_INFO, "Engine exited (status %d).\n", engine_exit_status);
        fb_trace("retro_run #%lu: engine exited, requesting shutdown", runs);
        environ_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
    }

    if (engine)
    {
        fb = engine->framebuffer(&fbw, &fbh);
        /* a loaded state may bring another video mode with it */
        if (state_loaded && fb && fbw > 0 && fbh > 0)
        {
            state_loaded = 0;
            if (fbw != av_width || fbh != av_height)
                host_video_mode_changed(fbw, fbh);
        }
        fb = apply_gamma(fb, fbw, fbh);
    }

    if (frame_ready && fb)
        video_cb(fb, fbw, fbh, fbw * sizeof(uint32_t));
    else if (can_dupe)
        video_cb(NULL, fbw ? fbw : av_width, fbh ? fbh : av_height, 0);
    else if (fb)
        video_cb(fb, fbw, fbh, fbw * sizeof(uint32_t));

    output_audio(core_ff_internal && !frontend_ff_active);
    if (runs % 300 == 0 && fb_text_dump_active())
        fb_text_dump_flush();
    if (runs <= 5 || runs % 600 == 0)
        fb_trace("retro_run #%lu: end", runs);
}

/* Save states. The engine is suspended between retro_run() calls, so its
 * memory and stack stand still while they are read or replaced. */

static void state_message(const char *msg)
{
    /* not once per frame when a frontend keeps asking */
    if (strcmp(msg, state_last_msg) || run_count - state_last_msg_run > 180)
    {
        core_log(RETRO_LOG_WARN, "%s\n", msg);
        snprintf(state_last_msg, sizeof(state_last_msg), "%s", msg);
        state_last_msg_run = run_count;
        show_message(state_last_msg, 240);
    }
}

/* Rewind, run-ahead and netplay take a state every frame or so and may load
 * it in another process. One state takes too long to make for that. */
static const char *state_use_refused(void)
{
    int context = RETRO_SAVESTATE_CONTEXT_NORMAL;
    unsigned netplay_index = 0;

    if (environ_cb(RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT, &context) &&
        context != RETRO_SAVESTATE_CONTEXT_NORMAL)
        return "RomsetBOR: run-ahead and netplay are not supported, turn them off";
    if (environ_cb(RETRO_ENVIRONMENT_GET_NETPLAY_CLIENT_INDEX, &netplay_index))
        return "RomsetBOR: netplay is not supported";
    return NULL;
}

/* A frontend that rewinds does not say so; it shows as save after save with
 * only a few frames in between. */
static int state_saved_too_often(void)
{
    unsigned long gap = run_count - serialize_last_run;

    if (serialize_last_run && gap >= 1 && gap <= 10)
        serialize_burst++;
    else if (gap > 10 || !serialize_last_run)
        serialize_burst = 0;
    serialize_last_run = run_count;
    return serialize_burst >= 6;
}

RETRO_API size_t retro_serialize_size(void)
{
    return engine_state == ENGINE_NONE ? 0 : serialize_size;
}

RETRO_API bool retro_serialize(void *data, size_t size)
{
    char err[256];
    const char *refused;
    uint64_t t0;

    if (!serialize_size || !data)
        return false;
    /* never leave an older state in a buffer we did not fill */
    if (size >= 4)
        memset(data, 0, 4);
    if (engine_state != ENGINE_RUNNING)
        return false;
    refused = state_use_refused();
    if (!refused && state_saved_too_often())
        refused = "RomsetBOR: rewind and run-ahead are not supported, turn them off";
    if (refused)
    {
        state_message(refused);
        return false;
    }
    t0 = host_realtime_ms();
    if (!fb_state_mem_save(data, size, err, sizeof(err)))
    {
        char m[300];
        snprintf(m, sizeof(m), "RomsetBOR: not saved. %s", err);
        state_message(m);
        return false;
    }
    core_log(RETRO_LOG_INFO, "State saved in %u ms.\n", (unsigned)(host_realtime_ms() - t0));
    return true;
}

RETRO_API bool retro_unserialize(const void *data, size_t size)
{
    char err[256];
    const char *refused;
    unsigned t0;
    int port;

    if (!serialize_size || engine_state != ENGINE_RUNNING)
        return false;
    refused = state_use_refused();
    if (refused)
    {
        state_message(refused);
        return false;
    }
    t0 = host_realtime_ms();
    if (!fb_state_mem_load(data, size, err, sizeof(err)))
    {
        char m[300];
        snprintf(m, sizeof(m), "RomsetBOR: not loaded. %s", err);
        state_message(m);
        return false;
    }
    for (port = 0; port < 4; port++)
        host_set_rumble(port, 0);
    frame_ready = 0;
    state_loaded = 1;
    serialize_burst = 0;
    core_log(RETRO_LOG_INFO, "State loaded in %u ms.\n", host_realtime_ms() - t0);
    return true;
}
RETRO_API void retro_cheat_reset(void) {}
RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char *code) { (void)index; (void)enabled; (void)code; }
RETRO_API unsigned retro_get_region(void) { return RETRO_REGION_NTSC; }
RETRO_API void *retro_get_memory_data(unsigned id) { (void)id; return NULL; }
RETRO_API size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }

/* ------------------------------------------------------------------------ */
/* Helpers for the standalone host (not part of the libretro API)           */
/* ------------------------------------------------------------------------ */

int fartsbor_engine_loaded(void)
{
    return engine && engine_state == ENGINE_RUNNING;
}

int fartsbor_engine_loading(void)
{
    return loading;
}

const char *fartsbor_engine_id(void)
{
    return engine ? engine->id : "-";
}

unsigned fartsbor_engine_features(void)
{
    return engine ? engine->features : 0;
}

int fartsbor_move_list(int port, char *buf, int size)
{
    if (buf && size > 0)
        buf[0] = 0;
    if (!engine || engine_state != ENGINE_RUNNING || !engine->get_moves)
        return 0;
    return engine->get_moves(port, buf, size);
}

int fartsbor_weapon_count(int port)
{
    if (engine && engine->weapon_count)
        return engine->weapon_count(port);
    return 0;
}

int fartsbor_weapon_info(int port, int index, int *slot, char *name, int name_size)
{
    if (engine && engine->weapon_info)
        return engine->weapon_info(port, index, slot, name, name_size);
    if (name && name_size > 0)
        name[0] = 0;
    return 0;
}

int fartsbor_weapon_select(int port, int slot)
{
    if (engine && engine->weapon_select)
        return engine->weapon_select(port, slot);
    return 0;
}

int fartsbor_weapon_selected(int port)
{
    if (engine && engine->weapon_selected)
        return engine->weapon_selected(port);
    return 0;
}

const uint32_t *fartsbor_native_frame(int *width, int *height)
{
    if (width) *width = 0;
    if (height) *height = 0;
    if (!engine || engine_state != ENGINE_RUNNING)
        return NULL;
    return engine->framebuffer(width, height);
}

int fartsbor_engine_state(int *entity_count)
{
    if (entity_count) *entity_count = 0;
    if (!engine || engine_state != ENGINE_RUNNING || !engine->get_state)
        return 0;
    return engine->get_state(entity_count);
}

int fartsbor_capture_info(fb_capture_info *info)
{
    if (!info)
        return 0;
    memset(info, 0, sizeof(*info));
    if (!engine || engine_state != ENGINE_RUNNING || !engine->get_capture_info)
        return 0;
    return engine->get_capture_info(info);
}

int fartsbor_replay_active(void)
{
    return engine_replay_active();
}

