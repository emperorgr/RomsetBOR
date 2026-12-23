/* FartsBOR screen-state constants and engine capture info. */
#ifndef FB_STATE_H
#define FB_STATE_H

#define FB_STATE_NONE      0
#define FB_STATE_TITLE     1
#define FB_STATE_SELECT    2
#define FB_STATE_GAMEPLAY  3
#define FB_STATE_GAMEOVER  4
#define FB_STATE_STAGE     5

/* Detailed real-gameplay information reported by the active engine
 * (fb_engine_get_capture_info, see fb_state_impl.h). */
typedef struct fb_capture_info
{
    int state;               /* FB_STATE_* screen state */
    int entities;            /* engine entity count */
    int level_loaded;        /* a level is loaded */
    int level_type;          /* level->type (0 normal, 1 bonus, 2 no HUD/text) */
    int level_normal;        /* level type is normal/bonus (not text/cutscene) */
    int scene_active;        /* currentScene is playing */
    int text_active;         /* a textbox/dialogue is active */
    int player_spawned;      /* a player entity exists */
    int player_controllable; /* that player is alive and accepts input */
    int hud_visible;         /* status/life bars are drawn */
    int in_gameplay_level;   /* playable level, no scene/text, controllable player, HUD */
    int enemies_alive;       /* live enemy entities in the level */
    int enemies_onscreen;    /* live enemies with a visible sprite inside the screen bounds */
    int gameplay_ready;      /* strict real-fight frame predicate (see real_fight) */
    int replay_active;       /* OpenBOR recorded replay/demo playback (A_REC_PLAY) */
    float player_x;          /* first spawned player position (debug/auto-play) */
    float player_z;
    int scroll_left;         /* level scrolls toward screen-left (SCROLL_LEFT: direction left/leftright) */
    /* Optional real-fight classification fields (added 2026-12-22). Older
     * consumers ignore them; new capture/gameplay-test code uses them. */
    int level_playable;      /* normal playable stage (not menu/title/select/intro/world map) */
    int level_menu;          /* title/menu/select/config screen built as a level */
    int level_intro;         /* intro/cutscene/story/credits level */
    int level_worldmap;      /* world map / mission/stage select stage */
    int level_training;      /* tutorial/training/practice stage */
    int level_entry_type;    /* levels.txt entry type (0 normal, 1 cutscene, 2 select, 3 skip) */
    int input_active;        /* a player currently has input pressed */
    int input_response;      /* player actually moved/changed in response to input on this level */
    int enemies_visible;     /* live enemies with a drawable sprite (onscreen or not) */
    int real_fight;          /* strict single-frame real-fight predicate */
    char level_name[128];    /* level->name (empty when no level) */
    /* Fields used by the automatic test player (read only). */
    int enemies_inert;       /* on screen but can neither move nor attack, and never hit */
    int paused;              /* the pause menu is open */
    int num_modes;           /* level sets offered by the game mode menu (0 = not seen) */
    int goal_kind;           /* 0 none, 1 nearest live enemy, 2 end-of-level entity */
    float goal_dx;           /* goal position minus player position */
    float goal_dz;
} fb_capture_info;

#endif
