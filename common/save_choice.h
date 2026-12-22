/*
 * RomsetBOR - the "save states question": the setting, the per-game memory and
 * the choice of a save-state engine. Nothing here touches an engine or SDL.
 * See docs/save-question.md.
 */
#ifndef OB_SAVE_CHOICE_H
#define OB_SAVE_CHOICE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ----------------------------------------------------------- the setting */

enum { SC_ASK = 0, SC_ALWAYS, SC_NEVER };

/* "ask", "always", "never" (any case). Returns -1 for anything else. */
int sc_mode_parse(const char *text);
const char *sc_mode_name(int mode);

/* Sets key=value in a flat key=value file, keeping every other line.
 * Creates the file when it is missing. Returns 1 on success. */
int sc_config_set(const char *path, const char *key, const char *value);

/* Removes every "key=value" line whose key starts with `prefix` (lower case,
 * with underscores). Returns 1 on success. */
int sc_config_remove_prefix(const char *path, const char *prefix);

/* -------------------------------------------------------- per-game memory */

enum
{
    SC_NONE = 0,    /* never answered */
    SC_YES,         /* use the save-state engine */
    SC_NO,          /* use the best engine */
    SC_FAILED,      /* the save-state engine could not load the game */
    SC_PENDING      /* it was being loaded; still there next time = it crashed */
};

#define SC_KEY_MAX 3072
#define SC_FILE_NAME "save_state_choices.txt"

/* "fp:<64 hex>" for a standard .pak (same fingerprint as the known-game table,
 * so it survives renaming and moving), else "path:<full path, UTF-8>".
 * pak_path may be NULL (folders). Returns 0 if no key can be made. */
int sc_key(const char *pak_path, const char *any_path, char *out, size_t size);

#define SC_ENGINE_MAX 32

/* The stored answer; a missing or damaged file gives SC_NONE. `engine` (may be
 * NULL) receives the engine the answer stands for, or "". */
int sc_store_get(const char *file, const char *key, char *engine, size_t size);
/* Stores the answer and its engine (SC_NONE removes it). SC_YES and SC_NO need
 * an engine name. Damaged lines are dropped. */
int sc_store_put(const char *file, const char *key, int answer, const char *engine);
/* Forgets every answer. */
int sc_store_reset(const char *file);

/* --------------------------------------------------- which engine instead */

typedef struct
{
    int build;          /* upstream build */
    int webm;           /* plays WebM videos */
    int save_states;    /* from the one capability function */
    int analysed;       /* detection has a rating for this build */
    int unknown_count;
    int fatal_risk;
    int has_progress;   /* this build already holds saves for the game */
} sc_candidate;

/* Largest number of unknown items detection still calls acceptable
 * (detect.c HINT_UNKNOWN_TOLERANCE). */
#define SC_UNKNOWN_TOLERANCE 5

/* The save-state engine to offer instead of `primary`, or -1 when there is no
 * trustworthy one: it must have save states, be rated compatible, and play
 * WebM videos when the game has them. fab_only_build > 0 limits the choice to
 * that build. A build that already holds the game's saves wins, then fewest
 * unknown items, then the build nearest to primary's, then the newer one. */
int sc_pick_alternative(const sc_candidate *c, int count, int primary,
                        int need_webm, int fab_only_build);

#ifdef __cplusplus
}
#endif

#endif
