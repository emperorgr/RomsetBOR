/*
 * RomsetBOR - shared helper for the engines' loose-file path resolution.
 *
 * Unpacked games (and ZIP games extracted into the writable cache) are read
 * relative to the game root, not the process working directory.  The game
 * folder itself is only ever read.
 *
 * Header-only: every engine's libretroport.h includes this file and defines
 * the small static libretro_resolve_game_path() wrapper using the engine's
 * paksDir/packfile globals, so all engine builds share one implementation.
 */

#ifndef FB_GAME_PATH_H
#define FB_GAME_PATH_H

#include <stdio.h>
#include <string.h>
#include <ctype.h>

static int fb_game_path_ci_eq(const char *a, const char *b)
{
    if (!a || !b)
        return 0;
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

static int fb_game_path_ci_starts(const char *s, const char *prefix)
{
    if (!s || !prefix)
        return 0;
    while (*prefix)
    {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix))
            return 0;
        s++;
        prefix++;
    }
    return 1;
}

static int fb_game_path_exists(const char *path)
{
    FILE *f;
    if (!path || !path[0])
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* Streets of Rage X's loading.c opens "Paks/SORX.pak" to verify its own
 * header.  When the library holds that pak flattened and renamed in the
 * game root (no Paks/ folder), the self-check must find the active pak. */
static int fb_game_path_is_sorx_pak(const char *path)
{
    unsigned char m[4];
    FILE *f;
    size_t got;
    if (!path || !path[0])
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    got = fread(m, 1, sizeof(m), f);
    fclose(f);
    return got == 4 && m[0] == 0x1D && m[1] == 0x11 &&
           m[2] == 0x14 && m[3] == 0x7F;
}

/* Resolves a relative engine path against the game root.
 *   paks_dir  directory containing the pak, or the unpacked game root
 *   packfile  engine packfile string (kept for compatibility)
 * Returns out on success, NULL for absolute/invalid paths or overflow. */
static const char *fb_game_resolve_path(const char *relpath, const char *paks_dir,
                                        const char *packfile, char *out, size_t cap)
{
    char root[1024];
    char probe[1100];
    const char *base;
    size_t n;
    int pak_named_paks;

    if (!relpath || !out || cap < 2)
        return NULL;
    if (relpath[0] == '/' || relpath[0] == '\\' ||
        (relpath[0] && relpath[1] == ':'))
        return NULL;
    while (relpath[0] == '.' && (relpath[1] == '/' || relpath[1] == '\\'))
        relpath += 2;

    snprintf(root, sizeof(root), "%s", (paks_dir && paks_dir[0]) ? paks_dir : ".");
    n = strlen(root);
    while (n > 1 && (root[n - 1] == '/' || root[n - 1] == '\\'))
        root[--n] = 0;
    if (n == 0)
        strcpy(root, ".");

    {
        const char *s1 = strrchr(root, '/');
        const char *s2 = strrchr(root, '\\');
        base = (s1 && (!s2 || s1 > s2)) ? s1 + 1 : (s2 ? s2 + 1 : root);
    }
    pak_named_paks = fb_game_path_ci_eq(base, "paks");

    /* An unpacked game root (data/models.txt in this directory) is used
     * directly, even if its own folder name happens to be "Paks".  A pak in
     * a game's Paks/ folder uses the parent folder as the raw game root. */
    snprintf(probe, sizeof(probe), "%s/data/models.txt", root);
    if (fb_game_path_exists(probe))
        ;
    else if (pak_named_paks)
    {
        if (base == root)
            strcpy(root, ".");
        else
            root[base - root - 1] = 0;
    }
    else if (fb_game_path_ci_starts(relpath, "paks/") ||
             fb_game_path_ci_starts(relpath, "paks\\"))
    {
        snprintf(out, cap, "%s/%s", root, relpath + 5);
        if (!fb_game_path_exists(out) && fb_game_path_is_sorx_pak(packfile))
        {
            snprintf(out, cap, "%s", packfile);
        }
        return out;
    }

    if (snprintf(out, cap, "%s/%s", root, relpath) < 0 ||
        strlen(root) + 1 + strlen(relpath) >= cap)
        return NULL;
    return out;
}

#endif
