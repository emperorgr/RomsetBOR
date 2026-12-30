/*
 * FartsBOR - per-engine gameplay/text hook declarations.
 *
 * Included by the engine sources that implement the Batch E2 hooks. The
 * corresponding variables and helpers are defined by that engine's
 * libretro/glue.c, so every engine build gets its own private copies after the
 * per-engine partial link localises globals.
 */

#ifndef FB_ENGINE_H
#define FB_ENGINE_H

#include "fb_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set by the host before the engine runs (see ob_engine_settings). */
extern int fb_allow_cheats;
extern int fb_skip_intro;
extern int fb_auto_start;
/* Test player only; both stay 0 in normal play. */
extern int fb_bot_mode;
extern int fb_bot_modes;
#define FB_BOT_PICK_MODE(selector, count) \
    do { fb_bot_modes = (count); \
         if (fb_bot_mode > 0 && (count) > 1) (selector) = fb_bot_mode % (count); } while (0)
extern int fb_skip_outro;
extern int fb_skip_endings;
extern int fb_cheat_lives;
extern int fb_cheat_credits;
extern int fb_cheat_health;
extern int fb_cheat_onehit;
extern int fb_cheat_ammo;
extern int fb_cheat_stealth;      /* enemies cannot see/target players */
extern int fb_cheat_invincible;   /* player invulnerable */
extern int fb_cheat_hidden;       /* player sprite and shadow not drawn */
extern int fb_cheat_special;      /* player special/MP gauge stays full */
extern int fb_unlock_secrets;
extern int fb_lns_game;         /* ob_engine_settings.lns_game */
/* Called once when an engine has started: with --unlock-secrets on an LNS game
 * or a game that locks playable characters by clear count,
 * makes the game's .sav hold the clears its unlocks ask for. */
void fb_unlock_save_apply(void);
extern int fb_compat_profile;   /* OB_PROFILE_* from fb_profile.h */
extern char fb_start_as[64];
extern char fb_cheat_status[1024];
/* Pointer to the host's force-game-over request flag (NULL before settings). */
extern int *fb_force_gameover_ptr;
/* Non-zero during an automated capture run (god mode, no game/hiscore saves). */
extern int fb_capture_mode;

/* Translate one displayed string and record it for --dump-text.
 * Returns the original pointer when no translation matched. */
const char *fb_translate_display(const char *text);

/* Record a displayed string only (used where translation is not hooked). */
void fb_record_text(const char *text);

#ifdef __cplusplus
}
#endif

#endif
