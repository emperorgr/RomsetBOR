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
#include "pak_tag.h"
#include "fb_trace.h"
#include "fb_host.h"
#include "fb_translation.h"
#include "fb_profile.h"
#include "fb_savestate.h"
#include "pak_prepare.h"
#include "fb_content.h"
#include "fb_licenses.h"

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
    if (engine && engine->state_fixup)
        return engine->state_fixup(ctx);
    return 1;
}

static int mode_known = 0;
static int av_width = 320, av_height = 240;
static int av_max_width = 320, av_max_height = 240;

static uint64_t frame_count = 0;
static uint64_t virtual_usec = 0;

static int16_t audio_buffer[(AUDIO_RATE / 50 + 16) * 2];
static double audio_frac = 0.0;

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

void fartsbor_set_gameplay_options(const fb_gameplay_options *options)
{
    fb_translation_clear();
    fb_text_dump_close();
    host_force_gameover_request = 0;
    memset(&gameplay_options, 0, sizeof(gameplay_options));
    translation_path[0] = 0;
    dump_text_path[0] = 0;

    if (!options)
        return;
    gameplay_options = *options;
    gameplay_options_set = 1;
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
    settings.quick_exit = 1;
    settings.skip_outro = 1;
    settings.skip_endings = gameplay_options.skip_endings;
    settings.cheat_lives = gameplay_options.cheat_lives;
    settings.cheat_credits = gameplay_options.cheat_credits;
    settings.cheat_health = gameplay_options.cheat_health;
    settings.cheat_onehit = gameplay_options.cheat_onehit;
    settings.unlock_secrets = gameplay_options.unlock_secrets;
    settings.compat_profile = active_profile;
    settings.force_gameover = &host_force_gameover_request;
    snprintf(settings.start_as, sizeof(settings.start_as), "%s", gameplay_options.start_as);
    snprintf(settings.cheat_status, sizeof(settings.cheat_status), "%s", gameplay_options.cheat_status);
    engine->set_settings(&settings);
}

void fartsbor_force_gameover(void)
{
    host_force_gameover_request = 1;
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

static void host_yield_frame(void)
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

static void host_yield_idle(void)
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

static void engine_entry(void)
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
    static struct retro_variable vars[5];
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
    vars[4].key = NULL;
    vars[4].value = NULL;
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
    fb_text_dump_close();
    fb_translation_clear();
    gameplay_options_set = 0;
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
    info->library_version  = "1.0 beta 4 multi-engine" OB_BUILD_FLAVOR GIT_VERSION;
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
        if (engines[i].id == id && (allow_extra || !engines[i].extra))
        {
            if (engines[i].webm == want_webm) return i;
            if (found < 0) found = i;
        }
    return found;
}

/* Starts engine `idx` and runs it until it has finished loading the game.
 * Returns 1 on success, 0 if the engine stopped (error message in last_error). */
static int start_engine(int idx, const char *pak, const char *root_dir, const char *paks_dir, int is_raw_folder)
{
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
        settings.quick_exit = gameplay_options.quick_exit;
        settings.skip_outro = gameplay_options.skip_outro || gameplay_options.quick_exit;
        settings.skip_endings = gameplay_options.skip_endings;
        settings.cheat_lives = gameplay_options.cheat_lives;
        settings.cheat_credits = gameplay_options.cheat_credits;
        settings.cheat_health = gameplay_options.cheat_health;
        settings.cheat_onehit = gameplay_options.cheat_onehit;
        settings.unlock_secrets = gameplay_options.unlock_secrets;
        settings.compat_profile = active_profile;
        settings.force_gameover = &host_force_gameover_request;
        snprintf(settings.start_as, sizeof(settings.start_as), "%s", gameplay_options.start_as);
        snprintf(settings.cheat_status, sizeof(settings.cheat_status), "%s", gameplay_options.cheat_status);

        if (settings.allow_cheats) requested |= OB_FEATURE_CHEATS;
        if (settings.skip_intro) requested |= OB_FEATURE_SKIP_INTRO;
        if (settings.auto_start) requested |= OB_FEATURE_AUTO_START;
        if (settings.skip_outro) requested |= OB_FEATURE_SKIP_OUTRO;
        if (settings.skip_endings) requested |= OB_FEATURE_SKIP_ENDINGS;
        if (settings.cheat_lives || settings.cheat_credits || settings.cheat_health || settings.cheat_onehit)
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

    /* Each engine version gets its own data directory: the settings, high
     * score and save game files are raw structures whose layout differs
     * between versions (the same for a build and its WebM variant). */
    snprintf(engine_root, sizeof(engine_root), "%s%d/", root_dir, engines[idx].id);
    fb_trace("start_engine: make_dir '%s'", engine_root);
    make_dir(engine_root);
    fb_trace("start_engine: set_paths begin");
    if (!engine->set_paths(pak, engine_root, paks_dir))
    {
        snprintf(last_error, sizeof(last_error), "Path too long for the OpenBOR engine: %s", pak);
        fb_trace("start_engine: set_paths FAILED (path too long)");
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
        return 0;
    }
    fb_trace("start_engine: success");
    {
        char state_saves[PATH_LEN + 64];
        snprintf(state_saves, sizeof(state_saves), "%sSaves/", engine_root);
        if (engine->state_region && engine->state_preserve && engine->state_fixup &&
            fb_state_bind(engine->id, state_saves, active_pak_path, active_pak_hash, active_pak_size,
                          host_state_region, host_state_preserve, host_state_fixup,
                          engine_thread, fb_state_arena_stack_total()))
            fb_trace("save states: available (engine=%s heap=%llu)", engine->id,
                     (unsigned long long)fb_state_arena_heap_used());
        else
            fb_trace("save states: unavailable for engine %s", engine->id);
    }
    return 1;
}

RETRO_API bool retro_load_game(const struct retro_game_info *game)
{
    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_XRGB8888;
    static char save_base[PATH_LEN], root_dir[PATH_LEN], paks_dir[PATH_LEN];
    int order[MAX_ENGINES], cand[MAX_ENGINES], ncand = 0, n = 0, i, forced, first = -1;
    ob_detect_result det;
    char msg[600], tag[32];
    const char *load_path = game ? game->path : NULL;
    const char *tag_path = NULL;
    fb_pak_prepare_result prep;
    fb_content_result content;

    if (!game || !game->path || NUM_ENGINES == 0)
        return false;

    fb_state_unbind();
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
    active_pak_hash = content.hash;
    active_pak_size = content.size;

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

    if (forced >= 0)
        order[n++] = forced;
    else
    {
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

    msg[0] = 0;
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
            if (i > 0)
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
    fb_state_unbind();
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

        engine->set_pad(port, buttons);
    }
}

static void output_audio(void)
{
    size_t frames;

    audio_frac += (double)AUDIO_RATE / FPS;
    frames = (size_t)audio_frac;
    audio_frac -= frames;
    if (frames > sizeof(audio_buffer) / (2 * sizeof(int16_t)))
        frames = sizeof(audio_buffer) / (2 * sizeof(int16_t));

    if (engine_state != ENGINE_RUNNING || !engine->mix_audio(audio_buffer, (int)frames))
        memset(audio_buffer, 0, frames * 2 * sizeof(int16_t));

    audio_batch_cb(audio_buffer, frames);
}

RETRO_API void retro_run(void)
{
    const uint32_t *fb = NULL;
    int fbw = 0, fbh = 0;
    static unsigned long runs;

    runs++;
    if (runs <= 5 || runs % 600 == 0)
        fb_trace("retro_run #%lu: begin state=%d", runs, engine_state);

    {
        bool updated = false;
        if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated)
            update_options();
    }

    if (engine_state == ENGINE_RUNNING)
    {
        unsigned before = (unsigned)(virtual_usec / 1000);

        poll_input();
        advance_virtual_clock();
        engine->tick_rumble((unsigned)(virtual_usec / 1000) - before);

        frame_ready = 0;
        if (runs <= 5 || runs % 600 == 0)
            fb_trace("retro_run #%lu: co_switch->engine", runs);
        fb_state_arena_enter_engine();
        co_switch(engine_thread);
        fb_state_arena_leave_engine();
        if (runs <= 5 || runs % 600 == 0)
            fb_trace("retro_run #%lu: co_switch<-engine state=%d frame_ready=%d", runs, engine_state, frame_ready);
    }
    else
    {
        input_poll_cb();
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
        fb = apply_gamma(fb, fbw, fbh);
    }

    if (frame_ready && fb)
        video_cb(fb, fbw, fbh, fbw * sizeof(uint32_t));
    else if (can_dupe)
        video_cb(NULL, fbw ? fbw : av_width, fbh ? fbh : av_height, 0);
    else if (fb)
        video_cb(fb, fbw, fbh, fbw * sizeof(uint32_t));

    output_audio();
    if (runs % 300 == 0 && fb_text_dump_active())
        fb_text_dump_flush();
    if (runs <= 5 || runs % 600 == 0)
        fb_trace("retro_run #%lu: end", runs);
}

RETRO_API size_t retro_serialize_size(void) { return 0; }
RETRO_API bool retro_serialize(void *data, size_t size) { (void)data; (void)size; return false; }
RETRO_API bool retro_unserialize(const void *data, size_t size) { (void)data; (void)size; return false; }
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

int fartsbor_move_list(int port, char *buf, int size)
{
    if (buf && size > 0)
        buf[0] = 0;
    if (!engine || engine_state != ENGINE_RUNNING || !engine->get_moves)
        return 0;
    return engine->get_moves(port, buf, size);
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

