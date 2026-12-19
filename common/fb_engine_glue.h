/*
 * FartsBOR - implementation of the per-engine Batch E2 hooks.
 *
 * Included once by each supported engine's libretro/glue.c. The variables are
 * private to that engine after the per-engine partial link localises globals.
 */

#ifndef FB_ENGINE_GLUE_H
#define FB_ENGINE_GLUE_H

#include "fb_engine.h"
#include "fb_translation.h"

int fb_allow_cheats;
int fb_skip_intro;
int fb_auto_start;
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
    fb_skip_outro = settings->skip_outro || settings->quick_exit;
    fb_skip_endings = settings->skip_endings;
    fb_cheat_lives = settings->cheat_lives;
    fb_cheat_credits = settings->cheat_credits;
    fb_cheat_health = settings->cheat_health;
    fb_cheat_onehit = settings->cheat_onehit;
    fb_unlock_secrets = settings->unlock_secrets;
    fb_compat_profile = settings->compat_profile;
    fb_force_gameover_ptr = settings->force_gameover;
    snprintf(fb_start_as, sizeof(fb_start_as), "%s", settings->start_as);
    snprintf(fb_cheat_status, sizeof(fb_cheat_status), "%s", settings->cheat_status);
}

#endif
