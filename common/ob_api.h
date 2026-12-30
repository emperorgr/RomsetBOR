/*
 * OpenBOR multi-engine libretro core - interface between the common libretro
 * layer (common/libretro.c) and one OpenBOR engine build (engines/<ver>/).
 *
 * Each engine version is compiled into a single relocatable object in which
 * every global symbol is made local except its ob_engine_<ver>() accessor,
 * so several engine versions can live in the same core without clashing.
 */

#ifndef OB_API_H
#define OB_API_H

#include <stdint.h>
#include "fb_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OB_API_VERSION 3

/* Engine capability bits (ob_engine.features). */
#define OB_FEATURE_CHEATS        (1u << 0)
#define OB_FEATURE_SKIP_INTRO    (1u << 1)
#define OB_FEATURE_AUTO_START    (1u << 2)
#define OB_FEATURE_TRANSLATION   (1u << 3)
#define OB_FEATURE_SKIP_ENDINGS  (1u << 4)
#define OB_FEATURE_SKIP_OUTRO    (1u << 5)
#define OB_FEATURE_DIRECT_CHEATS (1u << 6)
#define OB_FEATURE_UNLOCK_SECRETS (1u << 7)
#define OB_FEATURE_START_AS      (1u << 8)
#define OB_FEATURE_RUNTIME_CHEATS (1u << 9)
#define OB_FEATURE_WEAPON_CHEAT  (1u << 10)

/* Runtime cheat toggles (ob_engine.set_cheats / get_cheats). */
#define OB_CHEAT_LIVES        (1u << 0)
#define OB_CHEAT_CREDITS      (1u << 1)
#define OB_CHEAT_HEALTH       (1u << 2)
#define OB_CHEAT_ONEHIT       (1u << 3)
#define OB_CHEAT_AMMO         (1u << 4)
#define OB_CHEAT_STEALTH      (1u << 5)  /* enemies cannot see/target the player */
#define OB_CHEAT_INVINCIBLE   (1u << 6)  /* player invulnerable */
#define OB_CHEAT_HIDDEN       (1u << 7)  /* player sprite and shadow not drawn */
#define OB_CHEAT_SPECIAL      (1u << 8)  /* player special/MP gauge stays full */
#define OB_CHEAT_ALL          0x1FFu

/* log levels (same values as enum retro_log_level) */
#define OB_LOG_DEBUG 0
#define OB_LOG_INFO  1
#define OB_LOG_WARN  2
#define OB_LOG_ERROR 3

/* Services the libretro layer offers to the engine (called on the engine
 * coroutine). */
typedef struct ob_host
{
    int api_version;

    /* a finished frame is ready in the engine framebuffer */
    void (*yield_frame)(void);
    /* the engine waits on its clock without drawing */
    void (*yield_idle)(void);
    /* non-zero while the frontend unloads the game (must not yield) */
    int (*unloading)(void);
    /* borShutdown() message (status != 0: error) */
    void (*shutdown_message)(int status, const char *msg);
    /* wall clock in ms (UI pacing only) */
    unsigned (*realtime_ms)(void);
    /* virtual engine clock in microseconds */
    uint64_t (*virtual_usec)(void);
    /* the engine framebuffer changed size */
    void (*video_mode_changed)(int width, int height);
    /* rumble, strength 0..65535 */
    void (*set_rumble)(int port, uint16_t strength);
    /* log a preformatted line */
    void (*log)(int level, const char *msg);
    /* borExit(): the engine has finished; never returns */
    void (*engine_exit)(int status);
    /* optional raw keyboard state (SDL key name, e.g. "F1", "Z"); NULL/0 when
     * the frontend gives no keyboard access (a libretro core normally does not) */
    int (*raw_key_down)(const char *name);
} ob_host;

/* Gameplay options passed to an engine before startup(). Engines that do not
 * implement a feature leave its bit out of ob_engine.features. */
typedef struct ob_engine_settings
{
    int api_version;
    int allow_cheats;
    int skip_intro;
    int auto_start;
    int bot_mode;               /* test player: preselect this level set (0 = off) */
    int skip_outro;
    int skip_endings;
    int quick_exit;             /* implies skip_outro */
    /* Direct gameplay cheats (applied by the engine each frame). */
    int cheat_lives;
    int cheat_credits;
    int cheat_health;
    int cheat_onehit;
    int cheat_ammo;             /* unlimited ammo for player-held weapons */
    int unlock_secrets;         /* expose secret/hidden playable characters */
    int lns_game;               /* with unlock_secrets: 0 = not an LNS game, 1 = LNS
                                   game, 2 = made for the Final Fight LNS fork */
    char start_as[64];          /* skip select and start P1 as this model ("" = off) */
    char cheat_status[1024];    /* append JSON state lines here for tests/Romset Studio ("" = off) */
    int compat_profile;         /* OB_PROFILE_* from common/fb_profile.h (0 = normal) */
    int *force_gameover;        /* host sets to 1 to force game over (NULL = off) */
    int capture_mode;           /* capture run: god mode, no score/save writes */
} ob_engine_settings;

/* What an engine build provides. */
typedef struct ob_engine
{
    int api_version;
    const char *id;            /* "6391" */
    const char *name;          /* "v3.0 Build 6391" */

    void (*set_host)(const ob_host *host);

    /* Configure paths before main(): game pak, writable root (ends with
     * '/', contains Saves/ Logs/ ScreenShots/) and the pak's directory.
     * Returns 0 if a path does not fit the engine's buffers. */
    int (*set_paths)(const char *pak, const char *root_dir, const char *paks_dir);

    /* Engine entry point, runs on the engine coroutine; ends in
     * host->engine_exit(). */
    void (*main)(void);

    /* Non-zero once the engine finished loading the game (startup()). */
    int (*startup_done)(void);

    /* Called on the engine coroutine when it resumes while the host is
     * unloading: saves settings, frees everything, ends in engine_exit(). */
    void (*shutdown)(void);

    /* Input: RetroPad bitmask per port (bit = RETRO_DEVICE_ID_JOYPAD_*) */
    void (*set_pad)(int port, uint32_t buttons);
    void (*tick_rumble)(unsigned elapsed_ms);
    int (*analog_enabled)(void);

    /* Video: last converted frame, XRGB8888, pitch = width * 4 */
    const uint32_t *(*framebuffer)(int *width, int *height);
    void (*video_free)(void);

    /* Audio: mix `frames` stereo frames at 44.1 kHz into `out`.
     * Returns 0 (and leaves out untouched) when the engine has no audio. */
    int (*mix_audio)(int16_t *out, int frames);

    /* F1 move-list overlay: write the current character's com/freespecial
     * and cancel definitions into buf (NUL terminated). Returns the number
     * of bytes written, 0 when unavailable (no character, or this engine
     * build has no implementation). May be NULL for builds that predate
     * this field. */
    int (*get_moves)(int port, char *buf, int size);

    /* Batch E2: gameplay hooks (cheats, intro/auto-start, ending/outro).
     * NULL/0 for engines that do not implement them. */
    void (*set_settings)(const ob_engine_settings *settings);
    unsigned features;          /* OB_FEATURE_* */

    /* Current screen state (FB_STATE_*) and entity count for capture/auto-play.
     * NULL/0 for engines that do not implement it. */
    int (*get_state)(int *entity_count);

    /* Save states: enumerates this engine build's writable data/bss ranges
     * (index 0,1,...; returns non-zero while a range exists). */
    int (*state_region)(int index, void **lo, void **hi);
    /* Save/repair process-owned handles (FILE*, pack fds) around a restore. */
    void (*state_preserve)(void *ctx, int ctx_size);
    int (*state_fixup)(void *ctx);
    /* Detailed real-gameplay detection (level/player/HUD/enemies). May be NULL. */
    int (*get_capture_info)(fb_capture_info *info);
    /* Optional: non-NULL reason when save/load must be refused right now
     * (for example active WebM decoding threads). May be NULL. */
    const char *(*state_block_reason)(void);
    /* Optional. state_suspend stops whatever cannot be part of a state (video
     * decoder threads) before memory is copied or replaced; it restarts by
     * itself. With it, saving and loading work while state_block_reason is set,
     * and only rewind history is not recorded then. */
    void (*state_suspend)(void);
    /* Optional: non-zero while a video that never ends is playing. */
    int (*state_looping_video)(void);
    /* Runtime cheat toggles (OB_CHEAT_*). Engines that implement them set
     * OB_FEATURE_RUNTIME_CHEATS; NULL/0 otherwise. */
    void (*set_cheats)(unsigned int mask);
    unsigned int (*get_cheats)(void);
    /* Give-weapon helpers (OB_FEATURE_WEAPON_CHEAT).  weapon_count returns
     * the number of usable weapon item models for player `port`'s current
     * character (0 when unavailable); a game with no weapon item models at
     * all falls back to usable weapons-list forms.  weapon_info fills an
     * opaque positive token (passed back to weapon_select) and display name
     * for entry `index`: cleaned item/model name (no weapon-number suffix
     * unless needed to distinguish duplicate or unnamed entries).
     * weapon_select applies token (0 = None/default) to player `port` through
     * the engine item-pickup path; none drops the held weapon.  weapon_selected
     * returns the active token (0 = None). */
    int (*weapon_count)(int port);
    int (*weapon_info)(int port, int index, int *slot, char *name, int name_size);
    int (*weapon_select)(int port, int slot);
    int (*weapon_selected)(int port);
} ob_engine;

const ob_engine *ob_engine_3711(void);
const ob_engine *ob_engine_4153(void);
const ob_engine *ob_engine_6391(void);
const ob_engine *ob_engine_7555(void);
const ob_engine *ob_engine_7735(void);
const ob_engine *ob_engine_8025(void);
const ob_engine *ob_engine_8025_webm(void);

#ifdef __cplusplus
}
#endif

#endif
