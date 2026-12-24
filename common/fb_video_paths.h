/*
 * RomsetBOR - "scenes", "backgrounds", "levels" and "models" of data/video.txt
 * that name something the game does not have.
 *
 * OpenBoR 2.1933 reads these commands in widescreen mode only, so old games
 * ship lines that were never used there (Battle Arena Toshinden Origin names
 * data/levels2.txt, which is not in its pak). The newer engines always obey
 * them and stop with "Error loading level list". Such a setting is dropped here
 * and the engine's default is used; a setting that names files is kept.
 *
 * Included by each engine's openbor.c after its packfile.h and the cust*
 * globals; called once video.txt has been read. No state of its own.
 */
#ifndef FB_VIDEO_PATHS_H
#define FB_VIDEO_PATHS_H

#include <stdio.h>
#include <stdlib.h>

/* loose: text files may also be read straight from disk (buffer_file) */
static int fb_video_file(const char *dir, const char *name, const char *ext, int loose)
{
    char path[256];
    FILE *file;
    int len = snprintf(path, sizeof(path), "%s%s%s", dir, name, ext);

    if(len < 0 || len >= (int)sizeof(path))
    {
        return 0;
    }
    if(testpackfile(path, packfile) >= 0)
    {
        return 1;
    }
    if(loose && (file = fopen(path, "rb")) != NULL)
    {
        fclose(file);
        return 1;
    }
    return 0;
}

static void fb_video_drop(const char *command, char **value)
{
    printf("data/video.txt: '%s %s' names nothing in this game, ignored.\n", command, *value);
    free(*value);
    *value = NULL;
}

static void fb_check_video_paths(void)
{
    /* The engine appends these names to the folder as written, slash or not */
    static const char *const scenes[] = { "logo.txt", "intro.txt", "howto.txt", "gameover.txt" };
    static const char *const bgs[] = { "title", "titleb", "logo", "select", "unlockbg", "hiscore" };
    static const char *const exts[] = { ".png", ".gif", ".pcx", ".bmp" };
    int i, j, found;

    if(custLevels && !(custLevels[0] && fb_video_file("data/", custLevels, "", 1)))
    {
        fb_video_drop("levels", &custLevels);
    }
    if(custModels && !(custModels[0] && fb_video_file("data/", custModels, "", 1)))
    {
        fb_video_drop("models", &custModels);
    }
    if(custScenes)
    {
        for(i = 0, found = 0; i < 4 && !found; i++)
        {
            found = fb_video_file(custScenes, scenes[i], "", 1);
        }
        if(!found)
        {
            fb_video_drop("scenes", &custScenes);
        }
    }
    if(custBkgrds)
    {
        for(i = 0, found = 0; i < 6 && !found; i++)
        {
            for(j = 0; j < 4 && !found; j++)
            {
                found = fb_video_file(custBkgrds, bgs[i], exts[j], 0);
            }
        }
        if(!found)
        {
            fb_video_drop("backgrounds", &custBkgrds);
        }
    }
}

#endif
