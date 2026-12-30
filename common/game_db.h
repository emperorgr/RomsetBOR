/*
 * RomsetBOR - game database lookup (romsetbor_gamedb.txt beside the program
 * or libretro core). Entries are matched by total file size and full SHA-256
 * (for split paks: SHA-256 of the concatenated lowercase part digests).
 */
#ifndef OB_GAME_DB_H
#define OB_GAME_DB_H

#include <stddef.h>
#include <stdint.h>

#define GDB_ENGINE_MAX 32
#define GDB_NAME_MAX   512

typedef struct
{
    char engine[GDB_ENGINE_MAX];
    char name[GDB_NAME_MAX];
} gdb_match;

/* lookup_file: path to romsetbor_gamedb.txt; NULL or "" means beside the
 * program/core. enabled = 0 disables database lookup. save_dir (passed to
 * gdb_lookup) holds the hash cache. */
void gdb_configure(int enabled, const char *lookup_file);
int gdb_enabled(void);

/* Optional log sink. Receives one line without a trailing newline. When no
 * sink is set, lines go to stderr with the [RomsetBOR] prefix. */
void gdb_set_log(void (*fn)(const char *line));

/* Returns 1 when the file's size and hash match a lookup row, filling out.
 * Missing/unreadable files, non-matching files and a missing or broken lookup
 * file return 0 (the caller continues with normal detection). */
int gdb_lookup(const char *path, const char *save_dir, gdb_match *out);

#endif
