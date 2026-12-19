/*
 * FartsBOR - in-engine screen-state function.
 * Included at the end of supported engines' openbor.c so it sees that
 * engine's real globals directly (no cross-TU symbol assumptions).
 */

#ifndef FB_STATE_IMPL_H
#define FB_STATE_IMPL_H

#include "fb_state.h"
#include <ctype.h>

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

/* The first level set in many mods is a MENU/TITLE set: its custom title
 * screen is an ordinary level that may spawn demo player entities, so the
 * level pointer and the player array cannot tell it from gameplay. The set
 * name is the mod's own label for that screen. A set named MENU/TITLE can also
 * contain real stage branches (e.g. Downtown Nekketsu), so only treat the
 * current level as menu/title when its own file or branch name says so. */
static int fb_state_is_menu_set(void)
{
    const char *name;
    const char *file;
    const char *branch = NULL;
    static const char *set_words[] = { "menu", "title" };
    static const char *level_words[] = { "menu", "title", "sel" };
    size_t w;
    int set_match = 0;

    if (!levelsets)
        return 0;
    name = levelsets[current_set].name;
    if (!name)
        return 0;
    for (w = 0; w < sizeof(set_words) / sizeof(set_words[0]); w++)
    {
        if (fb_state_has_word(name, set_words[w]))
        {
            set_match = 1;
            break;
        }
    }
    if (!set_match)
        return 0;
    if (!level || !level->name)
        return 1;
    file = level->name;
    for (w = 0; w < sizeof(level_words) / sizeof(level_words[0]); w++)
    {
        if (fb_state_has_word(file, level_words[w]))
            return 1;
    }
    if (current_level >= 0 &&
        current_level < levelsets[current_set].numlevels &&
        levelsets[current_set].levelorder)
    {
        branch = levelsets[current_set].levelorder[current_level].branchname;
        if (branch && (fb_state_has_word(branch, "menu") ||
                       fb_state_has_word(branch, "title")))
            return 1;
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
