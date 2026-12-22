/*
 * RomsetBOR - where the save-state files of one game live.
 *
 *   <engine folder>/Saves/states/<name>-<key>/state_slot_NN.rbst
 *
 * <key> is made from the content of a .pak (its size and directory table, so a
 * renamed pak keeps its slots); folders, ZIPs and unusual paks use their full
 * path instead. 8025_webm adds "_webm": it shares the 8025 engine folder.
 * Older releases kept one set of slots per engine, Saves/state_slot_NN.rbst;
 * those files are only ever read and copied, never changed.
 */
#ifndef OB_STATE_DIRS_H
#define OB_STATE_DIRS_H

#include <stddef.h>
#include <stdint.h>

/* What is loaded now. `saves_dir` ends with a separator, `content` is the
 * file or folder the game is read from, hash/size are the identity stored in
 * the state header. */
typedef struct
{
    const char *saves_dir;
    const char *engine_id;
    const char *content;
    uint64_t hash;
    uint64_t size;
} fb_state_game;

/* Path of slot `slot` of this game. With `create` the folders are made. */
int fb_state_dirs_slot_path(const fb_state_game *game, int slot, int create,
                            char *out, size_t out_size);

/* If the slot is empty, copies the newest matching state of this game from an
 * older location (the shared slot, or a folder left under another name) into
 * it. Returns 1 when a file was copied. */
int fb_state_dirs_import(const fb_state_game *game, int slot,
                         char *from, size_t from_size);

/* 1 when `saves_dir` holds a per-game save state of this content (any engine
 * variant). The older shared slot files are not looked at. */
int fb_state_dirs_has_game(const char *saves_dir, const char *content);

/* Writes through a temporary file, so a failed write keeps the old file. */
int fb_state_dirs_write_file(const char *path, const void *head, size_t head_size,
                             const void *body, size_t body_size);

#endif
