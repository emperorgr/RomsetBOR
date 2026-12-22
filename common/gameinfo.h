/*
 * RomsetBOR - game info (move lists, controls, notes) shared by the
 * standalone CLI extractor, the F1 move-list page and macro labels.
 */
#ifndef FB_GAMEINFO_H
#define FB_GAMEINFO_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gi_move
{
    char id[64];
    int has_name;
    char name[256];
    char auto_label[192];
    char input[128];
    char input_display[128];
    char source[24];
    char source_file[1024];
    double confidence;
    int needs_check;
} gi_move;

typedef struct gi_character
{
    char id[128];
    char name[256];
    char model_path[1024];
    gi_move *moves;
    int move_count;
    int move_cap;
} gi_character;

typedef struct gi_control
{
    char button[64];
    char action[192];
} gi_control;

typedef struct gi_image
{
    char file[1024];
    char kind[24];
} gi_image;

typedef struct gi_note
{
    char file[1024];
    char lang[16];
    char excerpt[1024];
} gi_note;

typedef struct gi_info
{
    int schema;
    char game[512];
    char pak_sha256[80];
    char generated[64];
    char description[4096];
    gi_control *controls;
    int control_count;
    gi_character *characters;
    int char_count;
    gi_image *images;
    int image_count;
    gi_note *notes;
    int note_count;
} gi_info;

/* Exact cache-key slug rule: lowercase ASCII A-Z, every maximal run of
 * characters outside [a-z0-9] becomes a single '-', strip leading/trailing
 * '-'. */
void gi_slugify(const char *key, char *out, size_t cap);

void gi_info_init(gi_info *info);
void gi_info_free(gi_info *info);

/* Load <dir>/<cache_key>.info.json and apply <dir>/<cache_key>.user.json
 * overrides (user.json is only ever read). Returns 1 when info.json was
 * loaded. */
int gi_load(const char *dir, const char *cache_key, gi_info *info);

/* Explicit paths variant (either may be NULL/""). */
int gi_load_files(const char *info_path, const char *user_path, gi_info *info);

/* Apply a Romset Studio user.json override file to an already loaded info. */
void gi_apply_user_json(gi_info *info, const char *path);

/* Find the gameinfo directory: explicit arg, ROMSETBOR_GAMEINFO_DIR, next to
 * the executable / save tree candidates. Returns 1 when an existing directory
 * was found (or the explicit path is non-empty), 0 otherwise. */
int gi_find_info_dir(const char *explicit_dir, const char *exe_dir,
                     char *out, size_t cap);

/* Find the label for a move by character (id/name, case-insensitive) and
 * canonical input sequence. Reads the info dir/key from the environment
 * (ROMSETBOR_GAMEINFO_DIR / ROMSETBOR_GAME_KEY). Returns 1 and fills out. */
int gi_lookup_move_label(const char *character, const char *sequence,
                         char *out, size_t cap);

/* Find a character by id/name/model alias (case-insensitive). -1 if absent. */
int gi_find_character(const gi_info *info, const char *key);

/* Find a move by id (case-insensitive). -1 if absent. */
int gi_find_move(const gi_character *ch, const char *move_id);

#ifdef __cplusplus
}
#endif

#endif
