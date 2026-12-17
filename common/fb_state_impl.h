/*
 * FartsBOR - in-engine screen-state function.
 * Included at the end of supported engines' openbor.c so it sees that
 * engine's real globals directly (no cross-TU symbol assumptions).
 */

#ifndef FB_STATE_IMPL_H
#define FB_STATE_IMPL_H

#include "fb_state.h"
#include <ctype.h>

/* The first level set in many mods is a MENU/TITLE set: its custom title
 * screen is an ordinary level that may spawn demo player entities, so the
 * level pointer and the player array cannot tell it from gameplay. The set
 * name is the mod's own label for that screen. */
static int fb_state_is_menu_set(void)
{
    const char *name;
    static const char *words[] = { "menu", "title" };
    size_t w;

    if (!levelsets)
        return 0;
    name = levelsets[current_set].name;
    if (!name)
        return 0;
    for (w = 0; w < sizeof(words) / sizeof(words[0]); w++)
    {
        const char *p = name;
        size_t n = strlen(words[w]);
        while (*p)
        {
            size_t i = 0;
            while (i < n && p[i] && tolower((unsigned char)p[i]) == words[w][i])
                i++;
            if (i == n)
                return 1;
            p++;
        }
    }
    return 0;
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
        return fb_state_is_menu_set() ? FB_STATE_TITLE : FB_STATE_GAMEPLAY;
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
        return fb_state_is_menu_set() ? FB_STATE_TITLE : FB_STATE_GAMEPLAY;
    if (titleScreen || menuScreen)
        return FB_STATE_TITLE;
    if (currentScene)
        return FB_STATE_NONE;
    if (!level && ent_count == 0)
        return FB_STATE_NONE;
    return FB_STATE_NONE;
}

#else /* 4153 / 6391 */

int fb_engine_get_state(int *entity_count)
{
    if (entity_count)
        *entity_count = ent_count;
    if (gameOver || hallOfFame || showComplete || enginecreditsScreen)
        return FB_STATE_GAMEOVER;
    if (selectScreen)
        return FB_STATE_SELECT;
    if (level && ent_count > 0)
        return fb_state_is_menu_set() ? FB_STATE_TITLE : FB_STATE_GAMEPLAY;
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

#endif
