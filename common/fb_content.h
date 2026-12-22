/*
 * RomsetBOR - game content resolution for .pak files, unpacked folders and
 * single-game ZIP archives.
 *
 * Unpacked folders and extracted ZIP trees are read-only: the game folder is
 * never written to.  ZIP archives are extracted into a private cache under the
 * writable OpenBOR root, keyed by the archive hash, with entry/size caps and
 * stale-cache cleanup.  The archive is never written next to.
 */

#ifndef FB_CONTENT_H
#define FB_CONTENT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FB_CONTENT_PATH_LEN 1024
#define FB_CONTENT_ZIP_MAX_ENTRIES 8192U
#define FB_CONTENT_ZIP_MAX_FILE   (2ULL << 30)
#define FB_CONTENT_ZIP_MAX_TOTAL  (4ULL << 30)
#define FB_CONTENT_ZIP_CACHE_MAX  (4ULL << 30)
#define FB_CONTENT_ZIP_CACHE_DIRS 32U

typedef struct fb_content_result
{
    int is_folder;                          /* playable content is a loose tree */
    int from_zip;                           /* extracted from a .zip archive */
    char path[FB_CONTENT_PATH_LEN];         /* resolved pak file or folder root */
    char pak_path[FB_CONTENT_PATH_LEN];     /* pak path/pass-name for the engine */
    char paks_dir[FB_CONTENT_PATH_LEN];     /* engine paksDir (game root for folder) */
    char hint_path[FB_CONTENT_PATH_LEN];    /* original user path (name/exe hints) */
    char content_hint[FB_CONTENT_PATH_LEN]; /* folder for hints inside the content */
    char cache_dir[FB_CONTENT_PATH_LEN];    /* extracted zip cache root (if zip) */
    uint64_t hash;                          /* stable content identity (save states) */
    uint64_t size;                          /* file or loose-tree byte size */
    char error[256];
} fb_content_result;

/* Resolves `input` (a .pak file, a folder containing data/models.txt or the
 * data folder itself, or a single-game .zip) using `openbor_root`
 * ("<save dir>/OpenBOR/") for private caches.  Returns 1 on success. */
int fb_content_resolve(const char *input, const char *openbor_root,
                       fb_content_result *out);

/* Lazily compute the save-state identity (hash/size) for resolved content. */
int fb_content_hash_path(const char *input, const char *resolved, int is_folder,
                         int from_zip, uint64_t *hash, uint64_t *size);

#ifdef __cplusplus
}
#endif

#endif
