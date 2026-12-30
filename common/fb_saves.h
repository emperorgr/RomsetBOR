/*
 * RomsetBOR --saves-with-game: per-game saves next to a loose .pak.
 *
 * The libretro core never enables this (the option is standalone-only).  When
 * enabled, engine file operations under the active engine's normal Saves
 * folder are mapped to the pak's folder using the pak's base name, save states
 * use the same prefix, existing normal-location files are copied on first use,
 * and an engine change backs up the files next to the game.
 */

#ifndef FB_SAVES_H
#define FB_SAVES_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Standalone option. Off by default; the libretro core never calls this. */
void fb_saves_set_enabled(int enabled);
int  fb_saves_enabled(void);

/* Bind or clear the active game context (called by common/libretro.c).  Only
 * loose .pak/.spk files (not folders, ZIPs or extracted ZIP caches) use it. */
int  fb_saves_bind(const char *engine_id, const char *engine_root,
                   const char *content_path, int is_folder, int from_zip);
void fb_saves_unbind(void);

/* 1 while a loose pak is bound and the feature is active (not in fallback). */
int  fb_saves_active(void);
/* 1 when the folder was not writable and the normal Saves location is used. */
int  fb_saves_in_fallback(void);

/* Map a path below the normal Saves directory, copying an existing file on
 * first use.  Returns 1 and fills out on success; 0 to use the path as is. */
int  fb_saves_map_path(const char *path, int is_write, int is_dir,
                       char *out, size_t out_size);

/* Save-state slot path: <pak folder>/<pak base name>.state_slot_NN.rbst.
 * `normal_path` is the usual per-game slot path used to copy on first use. */
int  fb_saves_state_slot_path(int slot, const char *normal_path, int create,
                              char *out, size_t out_size);

/* In fallback: records a file or folder just written or made under the normal
 * Saves folder (including save states under its states folder) so it is copied
 * back to the game folder later.  Other paths are ignored. */
void fb_saves_note_fallback(const char *path);

/* Fallback used when a write to the game folder fails: remember it and log
 * the one fallback line (later calls keep using the normal Saves location). */
void fb_saves_mark_fallback(const char *reason);

/* Engine-side hooks (used by the engine include and by fb_cheats_impl.h). */
void fb_saves_set_log(void (*fn)(const char *line));
void fb_saves_set_notice(void (*fn)(const char *text));

#ifdef __cplusplus
}
#endif

#endif
