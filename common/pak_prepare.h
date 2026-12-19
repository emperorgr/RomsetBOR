/*
 * RomsetBOR - in-memory pak signature repair and optional per-game pak
 * transforms (custom header, byte range, word swap) configured by
 * "<game.pak>.ini".  The original pak is never modified; a changed image is
 * materialised as a private copy under the writable OpenBOR save root.
 */
#ifndef FB_PAK_PREPARE_H
#define FB_PAK_PREPARE_H

#include <stddef.h>

typedef struct fb_pak_prepare_result
{
    char path[1024];       /* path to open with the engine (original or cache) */
    int  prepared;         /* 1 when path is a cached derived copy */
    int  repaired;         /* PACK magic was repaired */
    int  transformed;      /* a transform was applied */
    char message[256];
} fb_pak_prepare_result;

/* Returns 1 on success (path filled), 0 on a rejected transform/ini. */
int fb_pak_prepare(const char *pak_path, const char *save_root,
                   fb_pak_prepare_result *out);

#endif
