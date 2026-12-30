/*
 * OpenBOR - http://www.chronocrash.com
 * -----------------------------------------------------------------------
 * Licensed under a BSD-style license, see LICENSE in OpenBOR root for details.
 *
 * libretro port - engine side of the multi-engine interface (ob_api.h).
 *
 * Forwards the port's libretro_* services to the host and exposes this
 * engine build as an ob_engine. Every global of this engine build except
 * OB_ENGINE_ACCESSOR is made local at link time.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "libretroport.h"
#include "openbor.h"     /* same macros as the engine (e.g. shutdown -> borShutdown in 3711) */
#include "packfile.h"
#include "video.h"
#include "control.h"
#include "soundmix.h"
#include "sblaster.h"
#include "utils.h"
#include "ram.h"

#include "../../../common/move_list.h"

#include "../../../common/fb_engine_glue.h"
#include "../../../common/fb_engine_state.h"
#include "pak_tag.h"

#ifndef OB_ENGINE_ID
#error OB_ENGINE_ID must be defined (e.g. -DOB_ENGINE_ID=6391)
#endif
#define OB_STR2(x) #x
#define OB_STR(x) OB_STR2(x)
#define OB_CAT2(a, b) a##b
#define OB_CAT(a, b) OB_CAT2(a, b)
#define OB_ENGINE_ACCESSOR OB_CAT(ob_engine_, OB_ENGINE_ID)

/* ------------------------------------------------------------------------ */
/* Globals required by the engine                                           */
/* ------------------------------------------------------------------------ */

char packfile[MAX_FILENAME_LEN] = {"bor.pak"};
char paksDir[MAX_FILENAME_LEN];
char savesDir[MAX_FILENAME_LEN];
char logsDir[MAX_FILENAME_LEN];
char screenShotsDir[MAX_FILENAME_LEN];
char rootDir[MAX_FILENAME_LEN];

const ob_host *libretro_host = NULL;

void borShutdown(int status, const char *msg, ...);

/* ------------------------------------------------------------------------ */
/* Services used by the port and the patched engine files                   */
/* ------------------------------------------------------------------------ */

char *libretro_root_path(const char *relPath)
{
    static char filename[MAX_BUFFER_LEN];
    snprintf(filename, sizeof(filename), "%s%s", rootDir, relPath);
    return filename;
}

/* A pak renamed with an engine tag ("SORX [ob8025_webm].pak", see
 * pak_tag.h) is still found under its original name ("Paks/SORX.pak"),
 * which some mods open to check themselves. */
static int glue_is_sorx_magic(const char *path)
{
    unsigned char m[4];
    FILE *f = path ? fopen(path, "rb") : NULL;
    size_t got;
    if (!f)
        return 0;
    got = fread(m, 1, sizeof(m), f);
    fclose(f);
    return got == 4 && m[0] == 0x1D && m[1] == 0x11 &&
           m[2] == 0x14 && m[3] == 0x7F;
}

static const char *tagged_pak_fallback(char *resolved)
{
    char untagged[MAX_FILENAME_LEN];
    FILE *f = fopen(resolved, "rb");

    if (f)
    {
        fclose(f);
        return resolved;
    }
    if (ob_pak_untagged_name(packfile, untagged, sizeof(untagged)) &&
        !strcasecmp(ob_pak_basename(resolved), untagged))
        snprintf(resolved, MAX_BUFFER_LEN, "%s", packfile);
    return resolved;
}

static const char *paks_pak_fallback(char *resolved)
{
    FILE *f = fopen(resolved, "rb");
    if (f)
    {
        fclose(f);
        return resolved;
    }
    if (glue_is_sorx_magic(packfile))
        snprintf(resolved, MAX_BUFFER_LEN, "%s", packfile);
    return tagged_pak_fallback(resolved);
}

const char *libretro_resolve_game_path(const char *relpath)
{
    static char resolved[MAX_BUFFER_LEN];
    char root[MAX_BUFFER_LEN];
    const char *base;
    size_t n;

    if (!relpath || relpath[0] == '/' || relpath[0] == '\\' || (relpath[0] && relpath[1] == ':'))
        return NULL;
    while (relpath[0] == '.' && (relpath[1] == '/' || relpath[1] == '\\'))
        relpath += 2;

    /* game root: an unpacked game root (data/models.txt) is used directly;
     * otherwise it is the parent of paksDir when the pak sits in a "Paks"
     * folder. */
    snprintf(root, sizeof(root), "%s", paksDir);
    n = strlen(root);
    while (n && (root[n - 1] == '/' || root[n - 1] == '\\')) root[--n] = 0;
    {
        char probe[MAX_BUFFER_LEN];
        FILE *marker;
        snprintf(probe, sizeof(probe), "%s/data/models.txt", root);
        marker = fopen(probe, "rb");
        if (marker)
        {
            fclose(marker);
            base = NULL;
        }
        else
        {
            base = strrchr(root, '/');
            if (!base) base = strrchr(root, '\\');
            base = base ? base + 1 : root;
        }
    }
    if (!base)
        ; /* data/models.txt directly in paksDir: unpacked game root */
    else if (!strcasecmp(base, "paks"))
    {
        if (base == root) strcpy(root, ".");
        else root[base - root - 1] = 0;
    }
    else if (!strncasecmp(relpath, "paks/", 5) || !strncasecmp(relpath, "paks\\", 5))
    {
        /* pak not in a Paks folder: Paks/xxx means the pak's own folder */
        snprintf(resolved, sizeof(resolved), "%s/%s", paksDir, relpath + 5);
        return paks_pak_fallback(resolved);
    }
    snprintf(resolved, sizeof(resolved), "%s/%s", root, relpath);
    return tagged_pak_fallback(resolved);
}

void libretro_yield_frame(void)          { libretro_host->yield_frame(); }
void libretro_yield_idle(void)           { libretro_host->yield_idle(); }
int libretro_unloading(void)             { return libretro_host->unloading(); }
unsigned libretro_realtime_ms(void)      { return libretro_host->realtime_ms(); }
uint64_t libretro_virtual_usec(void)     { return libretro_host->virtual_usec(); }
void libretro_video_mode_changed(int w, int h) { libretro_host->video_mode_changed(w, h); }
void libretro_set_rumble(int port, uint16_t s) { libretro_host->set_rumble(port, s); }

void libretro_shutdown_message(int status, const char *msg)
{
    libretro_host->shutdown_message(status, msg);
}

void libretro_log(int level, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    libretro_host->log(level, buf);
}

void borExit(int reset)
{
    libretro_host->engine_exit(reset);
    for (;;) ; /* not reached */
}

/* ------------------------------------------------------------------------ */
/* ob_engine implementation                                                 */
/* ------------------------------------------------------------------------ */

static void glue_set_host(const ob_host *host)
{
    libretro_host = host;
}

static int glue_set_paths(const char *pak, const char *root_dir, const char *paks_dir)
{
    if (strlen(pak) >= MAX_FILENAME_LEN || strlen(root_dir) + 16 >= MAX_FILENAME_LEN ||
        strlen(paks_dir) >= MAX_FILENAME_LEN)
        return 0;

    strcpy(packfile, pak);
    strcpy(rootDir, root_dir);
    strcpy(paksDir, paks_dir);
    snprintf(savesDir, sizeof(savesDir), "%sSaves", rootDir);
    snprintf(logsDir, sizeof(logsDir), "%sLogs", rootDir);
    snprintf(screenShotsDir, sizeof(screenShotsDir), "%sScreenShots", rootDir);

    dirExists(rootDir, 1);
    dirExists(savesDir, 1);
    dirExists(logsDir, 1);
    dirExists(screenShotsDir, 1);
    return 1;
}

static void glue_main(void)
{
    static char arg0[] = "openbor";
    char *argv[2] = { arg0, NULL };

    setSystemRam();
    packfile_mode(0);
    video_init();
    openborMain(1, argv);
    borExit(0);
}

extern int startup_done;
static int glue_startup_done(void)
{
    return startup_done;
}

static void glue_shutdown(void)
{
    /* Never returns unless a shutdown is already in progress (then the
     * engine finishes it without yielding). */
    borShutdown(0, "");
}

static int glue_analog_enabled(void)
{
    return control_getjoyenabled();
}

static const uint32_t *glue_framebuffer(int *width, int *height)
{
    *width = libretro_fb_width;
    *height = libretro_fb_height;
    return libretro_framebuffer;
}

static int glue_mix_audio(int16_t *out, int frames)
{
    static unsigned char tmp[4096 * 2];
    int i;

    if (!libretro_audio_started)
        return 0;

#ifdef WEBM
    SB_lock_audio(); /* the WebM decoder threads feed the mixer */
#endif
    if (libretro_audio_bits == 16)
    {
        update_sample((unsigned char *)out, frames * 4);
    }
    else
    {
        if (frames * 2 > (int)sizeof(tmp))
            frames = sizeof(tmp) / 2;
        update_sample(tmp, frames * 2);
        for (i = 0; i < frames * 2; i++)
            out[i] = (int16_t)(((int)tmp[i] - 128) << 8);
    }
#ifdef WEBM
    SB_unlock_audio();
#endif
    return 1;
}

#ifdef WEBM
extern int movie_playback_state_blocked(void);
extern void movie_playback_state_suspend(void);
extern int movie_playback_state_looping(void);
extern void SB_release_audio_lock(void);
static const char *glue_state_block_reason(void)
{
    if (movie_playback_state_blocked())
        return "Rewind history is not recorded during WebM video playback";
    return NULL;
}
static void glue_state_suspend(void)
{
    movie_playback_state_suspend();
    SB_release_audio_lock();
}
#else
static const char *glue_state_block_reason(void)
{
    return NULL;
}
#define glue_state_suspend NULL
#define movie_playback_state_looping NULL
#endif

static const ob_engine engine = {
    OB_API_VERSION,
    OB_STR(OB_ENGINE_ID),
    OB_ENGINE_NAME,
    glue_set_host,
    glue_set_paths,
    glue_main,
    glue_startup_done,
    glue_shutdown,
    control_set_pad_state,
    control_tick_rumble,
    glue_analog_enabled,
    glue_framebuffer,
    video_exit,
    glue_mix_audio,
    glue_get_moves,
    glue_set_settings,
    OB_FEATURE_CHEATS | OB_FEATURE_SKIP_INTRO | OB_FEATURE_AUTO_START |
    OB_FEATURE_TRANSLATION | OB_FEATURE_SKIP_ENDINGS | OB_FEATURE_SKIP_OUTRO |
    OB_FEATURE_DIRECT_CHEATS | OB_FEATURE_UNLOCK_SECRETS | OB_FEATURE_START_AS | OB_FEATURE_RUNTIME_CHEATS | OB_FEATURE_WEAPON_CHEAT,
    glue_get_state,
    glue_state_region,
    glue_state_preserve,
    glue_state_fixup,
    glue_get_capture_info,
    glue_state_block_reason,
    glue_state_suspend,
    movie_playback_state_looping,
    glue_set_cheats,
    glue_get_cheats,
    glue_weapon_count,
    glue_weapon_info,
    glue_weapon_select,
    glue_weapon_selected,
};

const ob_engine *OB_ENGINE_ACCESSOR(void)
{
    return &engine;
}
