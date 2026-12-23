/*
 * FartsBOR - implementation of the per-engine Batch E2 hooks.
 *
 * Included once by each supported engine's libretro/glue.c. The variables are
 * private to that engine after the per-engine partial link localises globals.
 */

#ifndef FB_ENGINE_GLUE_H
#define FB_ENGINE_GLUE_H

#include <string.h>
#include "fb_engine.h"
#include "fb_translation.h"
#include "fb_engine_state.h"

int fb_allow_cheats;
int fb_skip_intro;
int fb_auto_start;
int fb_bot_mode;
int fb_bot_modes;
int fb_skip_outro;
int fb_skip_endings;
int fb_cheat_lives;
int fb_cheat_credits;
int fb_cheat_health;
int fb_cheat_onehit;
int fb_unlock_secrets;
int fb_compat_profile;
char fb_start_as[64];
char fb_cheat_status[1024];
int *fb_force_gameover_ptr;
int fb_capture_mode;

static char fb_engine_translate_buffer[8192];

const char *fb_translate_display(const char *text)
{
    if (!text)
        text = "";
    fb_text_dump_record(text);
    return fb_translation_apply(text, fb_engine_translate_buffer,
                                sizeof(fb_engine_translate_buffer));
}

void fb_record_text(const char *text)
{
    fb_text_dump_record(text ? text : "");
}

static void glue_set_settings(const ob_engine_settings *settings)
{
    if (!settings)
        return;
    fb_allow_cheats = settings->allow_cheats;
    fb_skip_intro = settings->skip_intro;
    fb_auto_start = settings->auto_start;
    fb_bot_mode = settings->bot_mode;
    fb_skip_outro = settings->skip_outro || settings->quick_exit;
    fb_skip_endings = settings->skip_endings;
    fb_cheat_lives = settings->cheat_lives;
    fb_cheat_credits = settings->cheat_credits;
    fb_cheat_health = settings->cheat_health;
    fb_cheat_onehit = settings->cheat_onehit;
    fb_unlock_secrets = settings->unlock_secrets;
    fb_compat_profile = settings->compat_profile;
    fb_force_gameover_ptr = settings->force_gameover;
    fb_capture_mode = settings->capture_mode;
    snprintf(fb_start_as, sizeof(fb_start_as), "%s", settings->start_as);
    snprintf(fb_cheat_status, sizeof(fb_cheat_status), "%s", settings->cheat_status);
}

/* ------------------------------------------------------------------------ */
/* Save-state glue (model writable data/bss ranges + OS-handle fixups)      */
/* ------------------------------------------------------------------------ */

#ifndef FB_GLUE_CAT2
#define FB_GLUE_CAT2(a, b) a##b
#define FB_GLUE_CAT(a, b) FB_GLUE_CAT2(a, b)
#endif

#ifdef FB_STATE_REGIONS
extern char FB_GLUE_CAT(__start_obdata_, OB_ENGINE_ID)[];
extern char FB_GLUE_CAT(__stop_obdata_, OB_ENGINE_ID)[];
extern char FB_GLUE_CAT(__start_obbss_, OB_ENGINE_ID)[];
extern char FB_GLUE_CAT(__stop_obbss_, OB_ENGINE_ID)[];
#endif

static int glue_state_region(int index, void **lo, void **hi)
{
    if (lo) *lo = NULL;
    if (hi) *hi = NULL;
#ifdef FB_STATE_REGIONS
    if (index == 0)
    {
        if (lo) *lo = FB_GLUE_CAT(__start_obdata_, OB_ENGINE_ID);
        if (hi) *hi = FB_GLUE_CAT(__stop_obdata_, OB_ENGINE_ID);
        return 1;
    }
    if (index == 1)
    {
        if (lo) *lo = FB_GLUE_CAT(__start_obbss_, OB_ENGINE_ID);
        if (hi) *hi = FB_GLUE_CAT(__stop_obbss_, OB_ENGINE_ID);
        return 1;
    }
#else
    (void)index;
#endif
    return 0;
}

extern FILE *openborLog;
extern FILE *scriptLog;
#ifdef FB_STATE_PACKFILE_FIXUP
extern void fb_packfile_state_preserve(fb_engine_live_ctx *ctx);
extern int  fb_packfile_state_fixup(fb_engine_live_ctx *ctx);
#endif

static void glue_state_preserve(void *ctx, int ctx_size)
{
    fb_engine_live_ctx *c = (fb_engine_live_ctx *)ctx;
    if (!c || ctx_size < (int)sizeof(*c))
        return;
    memset(c, 0, sizeof(*c));
    c->log_file = openborLog;
    c->script_log = scriptLog;
#ifdef FB_STATE_PACKFILE_FIXUP
    fb_packfile_state_preserve(c);
#endif
}

static int glue_state_fixup(void *ctx)
{
    fb_engine_live_ctx *c = (fb_engine_live_ctx *)ctx;
    if (!c)
        return 0;
    openborLog = (FILE *)c->log_file;
    scriptLog = (FILE *)c->script_log;
#ifdef FB_STATE_PACKFILE_FIXUP
    return fb_packfile_state_fixup(c);
#else
    return 1;
#endif
}

#endif
