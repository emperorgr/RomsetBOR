/*
 * FartsBOR - small host-facing helpers built on top of the libretro layer.
 * Used by the standalone host for the in-game helpers and Batch E2 options.
 */

#ifndef FB_HOST_H
#define FB_HOST_H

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
    const char *translation_file;   /* NULL/empty = off */
    const char *dump_text_file;     /* NULL/empty = off */
} fb_gameplay_options;

void fartsbor_set_gameplay_options(const fb_gameplay_options *options);

/* Optional raw keyboard provider for `key:` macro triggers (SDL key name). */
void fartsbor_set_key_provider(int (*fn)(const char *name));

/* Called when the host initiates a quick exit: makes the active engine skip
 * its outro/credits before retro_unload_game(). */
void fartsbor_force_quick_exit(void);

/* Called by the standalone capture bot to end the current gameplay level as a
 * game over on the next engine update (--capture-force-gameover). */
void fartsbor_force_gameover(void);

#ifdef __cplusplus
}
#endif

#endif
