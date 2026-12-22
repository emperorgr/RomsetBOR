/*
 * RomsetBOR - --extract-info / --extract-info-all game-info extractor.
 */
#ifndef FB_GAMEINFO_EXTRACT_H
#define FB_GAMEINFO_EXTRACT_H

#ifdef __cplusplus
extern "C" {
#endif

/* --extract-info <pak|folder> --out <dir> [--data-dir <dir>] [--force]
 * [--stats-csv <file>] */
int gameinfo_extract_one(const char *source, const char *out_dir,
                         const char *data_dir_override, int force,
                         const char *stats_csv, const char *exe_dir);

/* --extract-info-all --library <root> --out <dir> [--force]
 * [--stats-csv <file>]
 * Prints {"done":n,"total":m,"game":"..."} progress lines to stdout. */
int gameinfo_extract_all(const char *library_root, const char *out_dir,
                         int force, const char *stats_csv, const char *exe_dir);

#ifdef __cplusplus
}
#endif

#endif
