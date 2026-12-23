/*
 * FartsBOR - small host-facing helpers built on top of the libretro layer.
 * Used by the standalone host for the in-game helpers and Batch E2 options.
 */

#ifndef FB_HOST_H
#define FB_HOST_H

#include <stdint.h>
#include "fb_state.h"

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

#ifdef __cplusplus
}
#endif

#endif
