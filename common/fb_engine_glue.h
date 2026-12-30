/*
 * FartsBOR - implementation of the per-engine Batch E2 hooks.
 *
 * Included once by each supported engine's libretro/glue.c. The variables are
 * private to that engine after the per-engine partial link localises globals.
 */

#ifndef FB_ENGINE_GLUE_H
#define FB_ENGINE_GLUE_H

#include <string.h>
#include "ob_api.h"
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
int fb_cheat_ammo;
int fb_cheat_stealth;
int fb_cheat_invincible;
int fb_cheat_hidden;
int fb_cheat_special;
int fb_unlock_secrets;
int fb_lns_game;
int fb_compat_profile;
char fb_start_as[64];
char fb_cheat_status[1024];
int *fb_force_gameover_ptr;
int fb_capture_mode;

/* Pre-game settings (legacy fields) and the live host mask.  Once the host
 * sets the runtime mask it is authoritative for the five classic toggles, so
 * turning one off cannot be undone by an old settings copy. */
static int fb_setting_cheat_lives;
static int fb_setting_cheat_credits;
static int fb_setting_cheat_health;
static int fb_setting_cheat_onehit;
static int fb_setting_cheat_ammo;
static int fb_setting_cheat_special;
static unsigned int fb_runtime_cheats;
static int fb_runtime_cheats_set;

static void glue_recompute_cheats(void)
{
    if (fb_runtime_cheats_set)
    {
        fb_cheat_lives = (fb_runtime_cheats & OB_CHEAT_LIVES) ? 1 : 0;
        fb_cheat_credits = (fb_runtime_cheats & OB_CHEAT_CREDITS) ? 1 : 0;
        fb_cheat_health = (fb_runtime_cheats & OB_CHEAT_HEALTH) ? 1 : 0;
        fb_cheat_onehit = (fb_runtime_cheats & OB_CHEAT_ONEHIT) ? 1 : 0;
        fb_cheat_ammo = (fb_runtime_cheats & OB_CHEAT_AMMO) ? 1 : 0;
        fb_cheat_stealth = (fb_runtime_cheats & OB_CHEAT_STEALTH) ? 1 : 0;
        fb_cheat_invincible = (fb_runtime_cheats & OB_CHEAT_INVINCIBLE) ? 1 : 0;
        fb_cheat_hidden = (fb_runtime_cheats & OB_CHEAT_HIDDEN) ? 1 : 0;
        fb_cheat_special = (fb_runtime_cheats & OB_CHEAT_SPECIAL) ? 1 : 0;
    }
    else
    {
        fb_cheat_lives = fb_setting_cheat_lives;
        fb_cheat_credits = fb_setting_cheat_credits;
        fb_cheat_health = fb_setting_cheat_health;
        fb_cheat_onehit = fb_setting_cheat_onehit;
        fb_cheat_ammo = fb_setting_cheat_ammo;
        fb_cheat_stealth = 0;
        fb_cheat_invincible = 0;
        fb_cheat_hidden = 0;
        fb_cheat_special = 0;
    }
}

static void glue_set_cheats(unsigned int mask)
{
    fb_runtime_cheats = mask & OB_CHEAT_ALL;
    fb_runtime_cheats_set = 1;
    glue_recompute_cheats();
}

static unsigned int glue_get_cheats(void)
{
    unsigned int mask;

    if (fb_runtime_cheats_set)
        return fb_runtime_cheats;
    mask = 0;
    if (fb_cheat_lives) mask |= OB_CHEAT_LIVES;
    if (fb_cheat_credits) mask |= OB_CHEAT_CREDITS;
    if (fb_cheat_health) mask |= OB_CHEAT_HEALTH;
    if (fb_cheat_onehit) mask |= OB_CHEAT_ONEHIT;
    if (fb_cheat_ammo) mask |= OB_CHEAT_AMMO;
    if (fb_cheat_stealth) mask |= OB_CHEAT_STEALTH;
    if (fb_cheat_invincible) mask |= OB_CHEAT_INVINCIBLE;
    if (fb_cheat_hidden) mask |= OB_CHEAT_HIDDEN;
    if (fb_cheat_special) mask |= OB_CHEAT_SPECIAL;
    return mask;
}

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
    fb_setting_cheat_lives = settings->cheat_lives;
    fb_setting_cheat_credits = settings->cheat_credits;
    fb_setting_cheat_health = settings->cheat_health;
    fb_setting_cheat_onehit = settings->cheat_onehit;
    fb_setting_cheat_ammo = settings->cheat_ammo;
    fb_setting_cheat_special = 0;
    glue_recompute_cheats();
    fb_unlock_secrets = settings->unlock_secrets;
    fb_lns_game = settings->lns_game;
    fb_compat_profile = settings->compat_profile;
    fb_force_gameover_ptr = settings->force_gameover;
    fb_capture_mode = settings->capture_mode;
    snprintf(fb_start_as, sizeof(fb_start_as), "%s", settings->start_as);
    snprintf(fb_cheat_status, sizeof(fb_cheat_status), "%s", settings->cheat_status);
}

/* Give-weapon glue: implemented in openbor.c via fb_cheats_impl.h. */
extern int fb_weapon_count(int port);
extern int fb_weapon_info(int port, int index, int *slot, char *name, int name_size);
extern int fb_weapon_select(int port, int slot);
extern int fb_weapon_selected(int port);

static int glue_weapon_count(int port)
{
    return fb_weapon_count(port);
}

static int glue_weapon_info(int port, int index, int *slot, char *name, int name_size)
{
    return fb_weapon_info(port, index, slot, name, name_size);
}

static int glue_weapon_select(int port, int slot)
{
    return fb_weapon_select(port, slot);
}

static int glue_weapon_selected(int port)
{
    return fb_weapon_selected(port);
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
