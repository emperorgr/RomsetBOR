/*
 * FartsBOR - small host-facing helpers built on top of the libretro layer.
 * Used by the standalone host for the in-game helpers and Batch E2 options.
 */

#ifndef FB_HOST_H
#define FB_HOST_H

#include <stddef.h>
#include <stdint.h>
#include "fb_state.h"
#include "ob_api.h"

/* Runtime cheat toggle bits, shared with ob_engine.set_cheats/get_cheats. */
#define FB_CHEAT_LIVES        OB_CHEAT_LIVES
#define FB_CHEAT_CREDITS      OB_CHEAT_CREDITS
#define FB_CHEAT_HEALTH       OB_CHEAT_HEALTH
#define FB_CHEAT_ONEHIT       OB_CHEAT_ONEHIT
#define FB_CHEAT_AMMO         OB_CHEAT_AMMO
#define FB_CHEAT_STEALTH      OB_CHEAT_STEALTH    /* enemies cannot see/target the player */
#define FB_CHEAT_INVINCIBLE   OB_CHEAT_INVINCIBLE /* player invulnerable */
#define FB_CHEAT_HIDDEN       OB_CHEAT_HIDDEN     /* player sprite and shadow not drawn */
#define FB_CHEAT_SPECIAL      OB_CHEAT_SPECIAL    /* player special/MP gauge stays full */
#define FB_CHEAT_ALL          OB_CHEAT_ALL

/* fartsbor_engine_features() is provided by this core. */
#define FB_HAVE_ENGINE_FEATURES 1

#ifdef __cplusplus
extern "C" {
#endif

/* 1 while an engine is loaded and running. */
int fartsbor_engine_loaded(void);

/* 1 while the engine is still in startup() (the game is loading). The standalone
 * host skips its 60 fps pacing then, so a large model cache loads at full speed. */
int fartsbor_engine_loading(void);

/* Engine id ("7735") or "-" before an engine is started. */
const char *fartsbor_engine_id(void);

/* Feature bits (OB_FEATURE_*) of the loaded engine, or 0 before one starts. */
unsigned fartsbor_engine_features(void);

/* Current character's com/freespecial/cancel definitions for one player.
 * Returns bytes written, or 0 when this engine build cannot provide them. */
int fartsbor_move_list(int port, char *buf, int size);

/* Native engine framebuffer (pre-shader). The pointer stays valid while the
 * engine is suspended after retro_run(). */
const uint32_t *fartsbor_native_frame(int *width, int *height);

/* Engine screen state (FB_STATE_* in ob_api.h) and entity count. */
int fartsbor_engine_state(int *entity_count);

/* Detailed real-gameplay detection for capture/auto-play (returns 1 when
 * the active engine provides it and fills *info). */
int fartsbor_capture_info(fb_capture_info *info);

/* 1 while the active engine is playing a recorded replay/demo (A_REC_PLAY). */
int fartsbor_replay_active(void);

/* Last "Level Loaded:" name reported by the engine ("" before a level). */
const char *fartsbor_engine_stage(void);

/* Status passed to borExit() by the engine (0 = clean). */
int fartsbor_engine_exit_status(void);

/* Batch E2 gameplay/text options. Call before retro_load_game(). */
typedef struct fb_gameplay_options
{
    int allow_cheats;
    int skip_intro;
    int auto_start;
    int bot_mode;               /* test player only, 0 = off */
    int quick_exit;
    int skip_outro;
    int skip_endings;
    int cheat_lives;
    int cheat_credits;
    int cheat_health;
    int cheat_onehit;
    int cheat_ammo;
    int cheat_special;          /* keep player MP/special gauge full */
    int unlock_secrets;
    char start_as[64];
    char cheat_status[1024];        /* append JSON state lines (empty = off) */
    char macros_file[1024];         /* --macros override (empty = auto next to pak) */
    int macro_test;                 /* --macro-test JSON input/special lines */
    int capture_mode;               /* capture run: god mode, no save/hiscore writes */
    const char *translation_file;   /* NULL/empty = off */
    const char *dump_text_file;     /* NULL/empty = off */
} fb_gameplay_options;

void fartsbor_set_gameplay_options(const fb_gameplay_options *options);

/* Standalone option --saves-with-game (saves_with_game= in romsetbor.ini).
 * Off by default; the libretro core never calls this. */
void fartsbor_set_saves_with_game(int enabled);

/* The "save states question" (docs/save-question.md).
 *
 * fartsbor_load sends this only when the engine it is about to use has no save
 * states, nothing was chosen explicitly, and another engine that has them is
 * rated compatible. */
typedef struct
{
    const char *pak_path;       /* resolved .pak, NULL for a game folder */
    const char *content_path;   /* what the user opened */
    const char *engine;         /* the engine that would be used */
    const char *alternative;    /* a compatible engine with save states */
    /* where this game already has saved data */
    int saves_engine;           /* 1: with `engine` */
    int saves_alternative;      /* 1: with `alternative` */
    int saves_other;            /* build number of a third engine, or 0 */
} fb_save_question;

/* 1: use the alternative, 0: keep the engine, -1: stop loading (window closed). */
typedef int (*fb_save_question_fn)(const fb_save_question *question);

/* The standalone host answers the question; with NULL (libretro) the core
 * option "openbor_prefer_save_states" decides. A NULL-returning host that wants
 * no question at all (automation) installs a function returning 0. */
/* An answer the user already gave counts as their choice of engine. Called
 * before the automatic choice; returns 1 and the engine name when there is one.
 * fartsbor_remembered_engine_failed() says whether that engine was tried and
 * could not load the game. May be NULL. */
typedef int (*fb_save_remembered_fn)(const char *pak_path, const char *content_path,
                                     char *engine, size_t size);
void fartsbor_set_save_question(fb_save_question_fn fn, fb_save_remembered_fn remembered);
int fartsbor_remembered_engine_failed(void);

/* Whether the engine of this name (as in --list-engines) can save states in
 * this build. The one place that decides it. */
int fartsbor_engine_has_save_states(const char *name);

/* Optional raw keyboard provider for `key:` macro triggers (SDL key name). */
void fartsbor_set_key_provider(int (*fn)(const char *name));

/* Called when the host initiates a quick exit: makes the active engine skip
 * its outro/credits before retro_unload_game(). */
void fartsbor_force_quick_exit(void);

/* Called by the standalone capture bot to end the current gameplay level as a
 * game over on the next engine update (--capture-force-gameover). */
void fartsbor_force_gameover(void);

/* Called by the standalone capture bot to enable/disable the engine auto-start
 * navigation while a capture run is in progress. */
void fartsbor_set_auto_start(int enabled);
void fartsbor_set_bot_mode(int mode); /* automatic test player only */

/* Runtime gameplay cheats: live while a game runs, remembered across save
 * state loads. Returned/accepted mask uses the FB_CHEAT_* bits above. */
unsigned int fartsbor_get_cheats(void);
void fartsbor_set_cheats(unsigned int mask);
int fartsbor_get_cheat(unsigned int cheat);
void fartsbor_set_cheat(unsigned int cheat, int enabled);

/* Give-weapon helpers for the F1 Cheats tab.  Port is 0-based (player 1 = 0).
 * weapon_count/info describe the current character's usable weapons list
 * entries; weapon_select applies slot (0 = None) live.  All return 0 when the
 * loaded engine or game has no weapon support. */
int fartsbor_weapon_count(int port);
int fartsbor_weapon_info(int port, int index, int *slot, char *name, int name_size);
int fartsbor_weapon_select(int port, int slot);
int fartsbor_weapon_selected(int port);

#ifdef __cplusplus
}
#endif

#endif
