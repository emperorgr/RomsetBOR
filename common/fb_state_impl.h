/*
 * FartsBOR - in-engine screen-state and gameplay-detection functions.
 * Included at the end of supported engines' openbor.c so it sees that
 * engine's real globals directly (no cross-TU symbol assumptions).
 */

#ifndef FB_STATE_IMPL_H
#define FB_STATE_IMPL_H

#include "fb_state.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int fb_state_has_word(const char *text, const char *word)
{
    if (!text || !word || !word[0])
        return 0;
    while (*text)
    {
        size_t i = 0;
        while (word[i] && text[i] &&
               tolower((unsigned char)text[i]) == word[i])
            i++;
        if (!word[i])
            return 1;
        text++;
    }
    return 0;
}

static int fb_state_has_any(const char *text, const char *const *words, size_t count)
{
    size_t w;
    for (w = 0; w < count; w++)
        if (fb_state_has_word(text, words[w]))
            return 1;
    return 0;
}

/* Alphanumeric token matcher: avoids false hits such as "sel" inside "self". */
static int fb_state_has_token(const char *text, const char *word)
{
    size_t wl = strlen(word);
    if (!text || !wl)
        return 0;
    while (*text)
    {
        size_t i;
        while (*text && !isalnum((unsigned char)*text))
            text++;
        if (!*text)
            break;
        i = 0;
        while (text[i] && isalnum((unsigned char)text[i]))
            i++;
        if (i == wl)
        {
            size_t k;
            for (k = 0; k < wl; k++)
                if (tolower((unsigned char)text[k]) != word[k])
                    break;
            if (k == wl)
                return 1;
        }
        text += i;
    }
    return 0;
}

/* Compact substring match on lowercase letters/digits only ("world_map" -> "worldmap"). */
static int fb_state_has_compact(const char *text, const char *word)
{
    char buf[512];
    size_t n = 0, wl = strlen(word);
    if (!text || !wl)
        return 0;
    for (; *text && n + 1 < sizeof(buf); text++)
    {
        if (isalnum((unsigned char)*text))
            buf[n++] = (char)tolower((unsigned char)*text);
    }
    buf[n] = 0;
    if (!n)
        return 0;
    {
        size_t i;
        for (i = 0; i + wl <= n; i++)
        {
            size_t k;
            for (k = 0; k < wl; k++)
                if (buf[i + k] != word[k])
                    break;
            if (k == wl)
                return 1;
        }
    }
    return 0;
}

/* Classification bits for a level/branch/set name. */
#define FB_LVL_MENU      1
#define FB_LVL_INTRO     2
#define FB_LVL_WORLDMAP  4
#define FB_LVL_TRAINING  8

static int fb_state_classify_text(const char *text)
{
    int flags = 0;
    static const char *menu_words[] = {
        "menu", "title", "select", "charsel", "charselect", "options",
        "option", "config", "configuration", "controls"
    };
    static const char *menu_compact[] = {
        "mainmenu", "titlemenu", "titlescreen", "startscreen", "startmenu",
        "selectscreen", "charscreen", "characterselect", "optionsmenu",
        "configmenu", "pressstart"
    };
    static const char *intro_words[] = {
        "intro", "opening", "cutscene", "cinematic", "credits", "ending",
        "gameover", "splash", "logo", "scene", "trailer"
    };
    static const char *train_words[] = {
        "tutorial", "training", "practice", "howto"
    };
    static const char *world_words[] = {
        "worldmap", "world_map", "overmap", "overworld",
        "stageselect", "missionselect", "mapselect", "stage_select",
        "mission_select", "map_select"
    };
    size_t i;
    if (!text || !*text)
        return 0;
    for (i = 0; i < sizeof(menu_words) / sizeof(menu_words[0]); i++)
        if (fb_state_has_token(text, menu_words[i]))
            flags |= FB_LVL_MENU;
    for (i = 0; i < sizeof(menu_compact) / sizeof(menu_compact[0]); i++)
        if (fb_state_has_compact(text, menu_compact[i]))
            flags |= FB_LVL_MENU;
    for (i = 0; i < sizeof(intro_words) / sizeof(intro_words[0]); i++)
        if (fb_state_has_token(text, intro_words[i]))
            flags |= FB_LVL_INTRO;
    if (fb_state_has_compact(text, "intro") || fb_state_has_compact(text, "cutscene") ||
        fb_state_has_compact(text, "credits") || fb_state_has_compact(text, "gameover"))
        flags |= FB_LVL_INTRO;
    for (i = 0; i < sizeof(train_words) / sizeof(train_words[0]); i++)
        if (fb_state_has_token(text, train_words[i]))
            flags |= FB_LVL_TRAINING;
    for (i = 0; i < sizeof(world_words) / sizeof(world_words[0]); i++)
        if (fb_state_has_token(text, world_words[i]) || fb_state_has_compact(text, world_words[i]))
            flags |= FB_LVL_WORLDMAP;
    if ((fb_state_has_token(text, "world") && fb_state_has_token(text, "map")) ||
        (fb_state_has_token(text, "stage") && fb_state_has_token(text, "select")) ||
        (fb_state_has_token(text, "mission") && fb_state_has_token(text, "select")) ||
        (fb_state_has_token(text, "map") && fb_state_has_token(text, "select")))
        flags |= FB_LVL_WORLDMAP;
    return flags;
}

/* Classify the currently loaded level as a menu/title/select, intro/cutscene,
 * world map or training/tutorial level built as an ordinary level.  This is
 * what stops title-screen levels (for example The Suffering in Me's
 * data/levels/intro.txt, which spawns a scripted invisible timer "enemy") from
 * being accepted as gameplay. */
static void fb_state_level_classify(int *menu, int *intro, int *worldmap, int *training)
{
    int flags = 0;
    int entry_type = -1;
    const char *set_name = NULL;
    const char *branch = NULL;
    if (menu) *menu = 0;
    if (intro) *intro = 0;
    if (worldmap) *worldmap = 0;
    if (training) *training = 0;
    if (levelsets && current_set >= 0)
    {
        set_name = levelsets[current_set].name;
        if (set_name)
            flags |= fb_state_classify_text(set_name) & (FB_LVL_TRAINING | FB_LVL_WORLDMAP);
        if (current_level >= 0 &&
            current_level < levelsets[current_set].numlevels &&
            levelsets[current_set].levelorder)
        {
            branch = levelsets[current_set].levelorder[current_level].branchname;
            entry_type = (int)levelsets[current_set].levelorder[current_level].type;
            if (branch)
                flags |= fb_state_classify_text(branch);
        }
    }
    if (level && level->name)
        flags |= fb_state_classify_text(level->name);
    if (entry_type == 1)
        flags |= FB_LVL_INTRO;
    else if (entry_type == 2 || entry_type == 3)
        flags |= FB_LVL_MENU;
    /* Preserve the old rule for sets literally named MENU/TITLE: a real stage
     * branch inside such a set is not a menu unless its own name says so. The
     * per-level/branch classification above already handles title/menu names. */
    if (set_name && (fb_state_has_token(set_name, "menu") ||
                     fb_state_has_token(set_name, "title")))
    {
        int level_flags = 0;
        if (level && level->name)
            level_flags |= fb_state_classify_text(level->name);
        if (branch)
            level_flags |= fb_state_classify_text(branch);
        if (level_flags & (FB_LVL_MENU | FB_LVL_INTRO))
            flags |= FB_LVL_MENU;
    }
    /* Training/tutorial takes precedence over a generic "select" token inside
     * the level set name (e.g. Tutorial set with skipselect). */
    if (flags & FB_LVL_TRAINING)
        flags &= ~FB_LVL_MENU;
    if (menu) *menu = (flags & FB_LVL_MENU) != 0;
    if (intro) *intro = (flags & FB_LVL_INTRO) != 0;
    if (worldmap) *worldmap = (flags & FB_LVL_WORLDMAP) != 0;
    if (training) *training = (flags & FB_LVL_TRAINING) != 0;
}

static int fb_state_level_menu_kind(void)
{
    int menu = 0, intro = 0, worldmap = 0, training = 0;
    const char *name = (level && level->name) ? level->name : NULL;
    const char *branch = NULL;
    fb_state_level_classify(&menu, &intro, &worldmap, &training);
    if (!menu)
        return 0;
    if (levelsets && current_set >= 0 && current_level >= 0 &&
        current_level < levelsets[current_set].numlevels &&
        levelsets[current_set].levelorder)
        branch = levelsets[current_set].levelorder[current_level].branchname;
    if ((name && (fb_state_has_token(name, "title") || fb_state_has_compact(name, "titlescreen"))) ||
        (branch && (fb_state_has_token(branch, "title") || fb_state_has_compact(branch, "title"))))
        return FB_STATE_TITLE;
    return FB_STATE_STAGE;
}

static int fb_state_level_special_state(void)
{
    int menu = 0, intro = 0, worldmap = 0, training = 0;
    fb_state_level_classify(&menu, &intro, &worldmap, &training);
    if (menu)
        return fb_state_level_menu_kind();
    if (intro)
        return FB_STATE_NONE;
    if (worldmap)
        return FB_STATE_STAGE;
    (void)training;
    return -1;
}

/* Kept for older call sites: returns FB_STATE_TITLE/STAGE for a menu level,
 * FB_STATE_NONE when not a menu. */
static int fb_state_menu_level(void)
{
    return fb_state_level_menu_kind();
}

#if OB_ENGINE_NUM >= 7555

int fb_engine_get_state(int *entity_count)
{
    if (entity_count)
        *entity_count = ent_count;
    if (screen_status & (IN_SCREEN_GAME_OVER | IN_SCREEN_HALL_OF_FAME |
                         IN_SCREEN_SHOW_COMPLETE | IN_SCREEN_ENGINE_CREDIT))
        return FB_STATE_GAMEOVER;
    if (screen_status & IN_SCREEN_SELECT)
        return FB_STATE_SELECT;
    if (level && ent_count > 0)
    {
        int special = fb_state_level_special_state();
        return special >= 0 ? special : FB_STATE_GAMEPLAY;
    }
    if (screen_status & (IN_SCREEN_GAME_START_MENU | IN_SCREEN_NEW_GAME_MENU |
                         IN_SCREEN_LOAD_GAME_MENU))
        return FB_STATE_STAGE;
    if (screen_status & (IN_SCREEN_TITLE | IN_SCREEN_MENU |
                         IN_SCREEN_OPTIONS_MENU | IN_SCREEN_CONTROL_OPTIONS_MENU |
                         IN_SCREEN_SOUND_OPTIONS_MENU | IN_SCREEN_VIDEO_OPTIONS_MENU |
                         IN_SCREEN_SYSTEM_OPTIONS_MENU | IN_SCREEN_CHEAT_OPTIONS_MENU |
                         IN_SCREEN_BUTTON_CONFIG_MENU))
        return FB_STATE_TITLE;
    /* A logo/intro/story scene is not the title screen: the capture and gameplay bots
     * must skip it instead of saving it as the game's title picture. */
    if (currentScene)
        return FB_STATE_NONE;
    if (!level && ent_count == 0)
        return FB_STATE_NONE;
    return FB_STATE_NONE;
}

#elif OB_ENGINE_NUM == 3711

int fb_engine_get_state(int *entity_count)
{
    if (entity_count)
        *entity_count = ent_count;
    if (gameOver || hallOfFame || showComplete)
        return FB_STATE_GAMEOVER;
    if (selectScreen)
        return FB_STATE_SELECT;
    if (level && ent_count > 0)
    {
        int special = fb_state_level_special_state();
        return special >= 0 ? special : FB_STATE_GAMEPLAY;
    }
    if (titleScreen || menuScreen)
        return FB_STATE_TITLE;
    if (currentScene)
        return FB_STATE_NONE;
    if (!level && ent_count == 0)
        return FB_STATE_NONE;
    return FB_STATE_NONE;
}

#else /* 4153 / 6391 / 6330 */

int fb_engine_get_state(int *entity_count)
{
    if (entity_count)
        *entity_count = ent_count;
    if (gameOver || hallOfFame || showComplete || enginecreditsScreen)
        return FB_STATE_GAMEOVER;
    if (selectScreen)
        return FB_STATE_SELECT;
    if (level && ent_count > 0)
    {
        int special = fb_state_level_special_state();
        return special >= 0 ? special : FB_STATE_GAMEPLAY;
    }
    if (startgameMenu || newgameMenu || loadgameMenu)
        return FB_STATE_STAGE;
    if (titleScreen || menuScreen || optionsMenu)
        return FB_STATE_TITLE;
    if (currentScene)
        return FB_STATE_NONE;
    if (!level && ent_count == 0)
        return FB_STATE_NONE;
    return FB_STATE_NONE;
}

#endif

/* ------------------------------------------------------------------------ */
/* Real gameplay detection                                                  */
/* ------------------------------------------------------------------------ */

static int fb_cap_entity_health(entity *e)
{
#if OB_ENGINE_NUM == 6391 || OB_ENGINE_NUM == 6330
    return e->energy_status.health_current;
#elif OB_ENGINE_NUM >= 7555
    return e->energy_state.health_current;
#else
    return e->health;
#endif
}

static int fb_cap_entity_dead(entity *e)
{
#if OB_ENGINE_NUM >= 7555
    if (!e)
        return 1;
    return (e->death_state & DEATH_STATE_DEAD) != 0;
#else
    if (!e)
        return 1;
    return e->dead != 0;
#endif
}

static void fb_cap_entity_pos(entity *e, float *x, float *z, float *a)
{
#if OB_ENGINE_NUM == 3711
    *x = e->x;
    *z = e->z;
    *a = e->a;
#else
    *x = e->position.x;
    *z = e->position.z;
    *a = e->position.y;
#endif
}

/* An entity is actually drawn only when the current animation frame has a
 * real sprite index (frame "none" stores -1, as used by timer/helper enemies
 * such as The Suffering in Me's "Fake" intro actor). */
static int fb_cap_entity_visible(entity *e)
{
    int spr;
    long long nf, pos;
    if (!e || !e->exists || !e->animation || !e->animation->sprite)
        return 0;
    nf = (long long)e->animation->numframes;
    pos = (long long)e->animpos;
    if (nf <= 0 || pos < 0 || pos >= nf)
        return 0;
    spr = (int)e->animation->sprite[(int)pos];
    if (spr < 0)
        return 0;
    return (unsigned long long)spr < (unsigned long long)sprites_loaded;
}

static int fb_cap_entity_onscreen(float x, float z, float a)
{
    float sx, sy;
    float w = (float)videomodes.hRes;
    float h = (float)videomodes.vRes;

    if (w <= 0.0f)
        w = 320.0f;
    if (h <= 0.0f)
        h = 240.0f;
    sx = x - advancex;
    sy = (z - a) - advancey;
    return sx >= -24.0f && sx <= w + 24.0f &&
           sy >= -24.0f && sy <= h + 24.0f;
}

/* Per-level input-response latch. A game only counts as interactively
 * controllable after the player's position (or animation state) actually
 * changed while real input was pressed, not merely because the entity exists
 * and disablekeys is zero. */
static const void *fb_cap_last_level_ptr;
static int fb_cap_last_set;
static int fb_cap_last_idx;
static char fb_cap_last_level_name[128];
static int fb_cap_input_latch;
static int fb_cap_prev_valid;
static float fb_cap_prev_x, fb_cap_prev_z;
static int fb_cap_prev_anim;

static void fb_cap_reset_input(const void *lvl, const char *name)
{
    fb_cap_last_level_ptr = lvl;
    memset(fb_damagers, 0, sizeof(fb_damagers));
    fb_cap_last_set = current_set;
    fb_cap_last_idx = current_level;
    snprintf(fb_cap_last_level_name, sizeof(fb_cap_last_level_name), "%s",
             name ? name : "");
    fb_cap_input_latch = 0;
    fb_cap_prev_valid = 0;
    fb_cap_prev_x = fb_cap_prev_z = 0.0f;
    fb_cap_prev_anim = -1;
}

/* A live opponent for the fight test must be able to move or to attack.  An
 * entity with no walk speed (or nomove) and no animation that hits, throws or
 * spawns (a standing dummy, a punching bag) only counts once it has really
 * damaged the player; being hit by the player does not count. */
static int fb_cap_anim_offends(const s_anim *a)
{
    if (!a)
        return 0;
#if OB_ENGINE_NUM >= 7555
    return a->collision_attack || a->projectile || a->sub_entity_spawn ||
           a->sub_entity_summon || a->child_spawn;
#elif OB_ENGINE_NUM >= 6330 && OB_ENGINE_NUM != 4153
    return a->collision_attack || a->spawnframe || a->summonframe ||
           a->subentity >= 0 || (int)a->projectile.throwframe > 0;
#elif OB_ENGINE_NUM == 4153
    return a->attacks || a->spawnframe || a->summonframe ||
           a->subentity >= 0 || a->projectile.throwframe > 0;
#else
    return a->attacks || a->spawnframe || a->summonframe ||
           a->subentity >= 0 || a->throwframe >= 0;
#endif
}

static int fb_cap_entity_opponent(entity *e)
{
    int i;
#if OB_ENGINE_NUM >= 7555
    if (!(e->modeldata.aimove & AIMOVE1_NOMOVE) && e->modeldata.speed.x > 0 &&
#else
    if (!e->modeldata.nomove && e->modeldata.speed > 0 &&
#endif
        e->modeldata.animation && e->modeldata.animation[ANI_WALK])
        return 1;
    if (!e->modeldata.animation)
        return 1; /* unknown model layout: keep the old behaviour */
    for (i = 0; i < max_animations; i++)
        if (fb_cap_anim_offends(e->modeldata.animation[i]))
            return 1;
    for (i = 0; i < FB_DAMAGERS; i++)
        if (fb_damagers[i] == e)
            return 1;
    return 0;
}

int fb_engine_get_capture_info(fb_capture_info *info)
{
    int entities = 0;
    int i, p;
    int level_loaded, level_type, level_normal;
    int scene_active, text_active;
    int player_spawned = 0, player_controllable = 0;
    int hud_visible;
    int menu_level = 0, intro_level = 0, worldmap_level = 0, training_level = 0;
    int level_entry_type = -1;
    int enemies_alive = 0, enemies_onscreen = 0, enemies_visible = 0;
    int screen_gameplay;
    int any_input = 0;
    int first_player_anim = -1;
    float first_px = 0.0f, first_pz = 0.0f;
    int have_player_pos = 0;
    const char *level_name;
    float best_goal = 0.0f;

    if (!info)
        return 0;
    memset(info, 0, sizeof(*info));
    info->state = fb_engine_get_state(&entities);
    info->entities = entities;
    screen_gameplay = (info->state == FB_STATE_GAMEPLAY);
    level_name = (level && level->name) ? level->name : "";

    level_loaded = (level != NULL);
    level_type = level ? level->type : -1;
    /* OpenBOR level->type: 0 normal, 1 bonus, 2 text/no-HUD/cutscene level. */
    level_normal = level_loaded && (level_type == 0 || level_type == 1);
    scene_active = (currentScene != NULL && currentScene[0] != 0);
    text_active = (textbox != NULL);

    if (level_loaded)
    {
        fb_state_level_classify(&menu_level, &intro_level, &worldmap_level,
                                &training_level);
        if (levelsets && current_set >= 0 && current_level >= 0 &&
            current_level < levelsets[current_set].numlevels &&
            levelsets[current_set].levelorder)
            level_entry_type = (int)levelsets[current_set].levelorder[current_level].type;
    }

    info->level_loaded = level_loaded;
    info->level_type = level_loaded ? level_type : -1;
    info->level_normal = level_normal;
    info->level_menu = menu_level;
    info->level_intro = intro_level;
    info->level_worldmap = worldmap_level;
    info->level_training = training_level;
    info->level_entry_type = level_entry_type;
    info->level_playable = level_normal && !menu_level && !intro_level &&
                           !worldmap_level;
    info->scene_active = scene_active;
    info->text_active = text_active;
    info->replay_active = 0;
#if OB_ENGINE_NUM >= 4432
    if (playrecstatus && playrecstatus->status == A_REC_PLAY)
        info->replay_active = 1;
#endif
    info->scroll_left = (level && (level->scrolldir & SCROLL_LEFT)) ? 1 : 0;
    if (level && level->name)
        snprintf(info->level_name, sizeof(info->level_name), "%s", level->name);

    /* Reset the input-response latch whenever the level changes. */
    if (!level)
    {
        fb_cap_reset_input(NULL, "");
    }
    else if (fb_cap_last_level_ptr != (const void *)level ||
             fb_cap_last_set != current_set ||
             fb_cap_last_idx != current_level ||
             strcmp(fb_cap_last_level_name, level_name) != 0)
    {
        fb_cap_reset_input((const void *)level, level_name);
    }

    for (p = 0; p < MAX_PLAYERS; p++)
    {
        entity *e = player[p].ent;
        if (!e || !e->exists)
            continue;
        if (!(e->modeldata.type & TYPE_PLAYER))
            continue;
        if (fb_cap_entity_dead(e) || fb_cap_entity_health(e) <= 0)
            continue;
        if (!have_player_pos)
        {
            float pz, pa;
            fb_cap_entity_pos(e, &first_px, &pz, &pa);
            first_pz = pz;
            first_player_anim = (int)e->animnum;
            have_player_pos = 1;
        }
        fb_note_damage(p, e, fb_cap_entity_health(e));
        player_spawned = 1;
#if OB_ENGINE_NUM == 6330 || OB_ENGINE_NUM >= 6391
        if (!e->frozen && player[p].disablekeys == 0)
            player_controllable = 1;
#else
        if (!e->frozen)
            player_controllable = 1;
#endif
        if (((unsigned long long)player[p].keys |
             (unsigned long long)player[p].newkeys |
             (unsigned long long)player[p].playkeys) != 0)
            any_input = 1;
    }

    /* Observe whether pressed input actually moves or changes the player. */
    if (have_player_pos)
    {
        if (any_input && fb_cap_prev_valid)
        {
            float dx = first_px - fb_cap_prev_x;
            float dz = first_pz - fb_cap_prev_z;
            if (dx < 0.0f) dx = -dx;
            if (dz < 0.0f) dz = -dz;
            if (dx > 0.35f || dz > 0.35f)
                fb_cap_input_latch = 1;
            if (first_player_anim >= 0 && fb_cap_prev_anim >= 0 &&
                first_player_anim != fb_cap_prev_anim)
                fb_cap_input_latch = 1;
        }
        fb_cap_prev_x = first_px;
        fb_cap_prev_z = first_pz;
        fb_cap_prev_anim = first_player_anim;
        fb_cap_prev_valid = 1;
    }
    else
    {
        fb_cap_prev_valid = 0;
    }
    info->input_active = any_input;
    info->input_response = fb_cap_input_latch;

    hud_visible = screen_gameplay && level_normal && info->level_playable &&
                  !scene_active && !text_active && player_spawned &&
                  level && level->type != 2;

    if (level_loaded && ent_list)
    {
        for (i = 0; i < ent_max; i++)
        {
            entity *e = ent_list[i];
            float ex, ez, ea;
            int visible;
            if (!e || !e->exists)
                continue;
            if (!(e->modeldata.type & TYPE_ENEMY) ||
                (e->modeldata.type & TYPE_PLAYER))
                continue;
            if (fb_cap_entity_dead(e) || fb_cap_entity_health(e) <= 0)
                continue;
            enemies_alive++;
            visible = fb_cap_entity_visible(e);
            if (!visible)
                continue;
            enemies_visible++;
            fb_cap_entity_pos(e, &ex, &ez, &ea);
            if (!fb_cap_entity_opponent(e))
            {
                if (fb_cap_entity_onscreen(ex, ez, ea))
                    info->enemies_inert++;
                continue;
            }
            if (fb_cap_entity_onscreen(ex, ez, ea))
                enemies_onscreen++;
            if (have_player_pos)
            {
                float dx = ex - first_px, dz = ez - first_pz;
                float dist = (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz);
                if (!info->goal_kind || dist < best_goal)
                {
                    info->goal_kind = 1;
                    info->goal_dx = dx;
                    info->goal_dz = dz;
                    best_goal = dist;
                }
            }
        }
    }

    /* No enemy left to walk to: head for an end-of-level entity (door, exit). */
    if (level_loaded && ent_list && have_player_pos && !info->goal_kind)
        for (i = 0; i < ent_max; i++)
        {
            entity *e = ent_list[i];
            float ex, ez, ea;
            if (!e || !e->exists || !(e->modeldata.type & TYPE_ENDLEVEL))
                continue;
            fb_cap_entity_pos(e, &ex, &ez, &ea);
            info->goal_kind = 2;
            info->goal_dx = ex - first_px;
            info->goal_dz = ez - first_pz;
            break;
        }

#if OB_ENGINE_NUM >= 6330 && OB_ENGINE_NUM != 4153
    info->paused = (_pause == 2);
#else
    info->paused = (pause == 2);
#endif
    info->num_modes = fb_bot_modes;

    info->player_spawned = player_spawned;
    info->player_controllable = player_controllable;
    info->player_x = first_px;
    info->player_z = first_pz;
    info->hud_visible = hud_visible;
    info->in_gameplay_level = screen_gameplay && info->level_playable &&
                              !scene_active && !text_active &&
                              player_spawned && player_controllable && hud_visible;
    info->enemies_alive = enemies_alive;
    info->enemies_visible = enemies_visible;
    info->enemies_onscreen = enemies_onscreen;
    info->real_fight = info->in_gameplay_level && !training_level &&
                       fb_cap_input_latch && enemies_onscreen >= 1;
    info->gameplay_ready = info->real_fight;
    return 1;
}

#endif
