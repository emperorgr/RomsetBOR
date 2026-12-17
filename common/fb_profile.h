/*
 * RomsetBOR - per-game compatibility profiles.
 *
 * A profile is chosen from the pak path (folder or file name) before the engine
 * starts. It is only a small set of opt-in behaviour changes; every game without
 * a profile keeps the engine's normal behaviour.
 *
 * Header-only so the common layer and the engine builds can share the ids.
 */

#ifndef OB_PROFILE_H
#define OB_PROFILE_H

#include <string.h>
#include <ctype.h>

#define OB_PROFILE_NONE              0
/* Ghosts 'N Demons (2009 packed build): the old engine treated an uninitialised
 * global passed as a numeric property value as 0 instead of raising a script
 * exception. */
#define OB_PROFILE_GHOSTS_N_DEMONS   1
/* Final Fight LNS builds load a very large model cache; give startup() more
 * than the default 5 minutes. */
#define OB_PROFILE_FFLNS             2
/* Knights Of Valour (2014 bundled exe): the pak directory stores every
 * filestart with a constant bias (0x220d9) added; the bundled exe subtracts
 * it in its cached reader. */
#define OB_PROFILE_KOV               3

static int ob_profile_lower(char c)
{
    return tolower((unsigned char)c);
}

/* Case-insensitive substring search. */
static int ob_profile_contains(const char *text, const char *needle)
{
    size_t n = strlen(needle);
    const char *p;
    for (p = text; *p; p++)
    {
        size_t i;
        for (i = 0; i < n; i++)
        {
            if (!p[i] || ob_profile_lower(p[i]) != ob_profile_lower(needle[i]))
                break;
        }
        if (i == n)
            return 1;
    }
    return 0;
}

/* The profile for a game path, or OB_PROFILE_NONE. Matching the whole path also
 * covers a loose pak whose own name is generic ("GND.PAK") but whose folder is
 * not. */
static int ob_profile_for_path(const char *path)
{
    if (!path || !path[0])
        return OB_PROFILE_NONE;
    if (ob_profile_contains(path, "ghosts") && ob_profile_contains(path, "demon"))
        return OB_PROFILE_GHOSTS_N_DEMONS;
    if (ob_profile_contains(path, "final fight lns"))
        return OB_PROFILE_FFLNS;
    if (ob_profile_contains(path, "knights of valour"))
        return OB_PROFILE_KOV;
    return OB_PROFILE_NONE;
}

#endif
