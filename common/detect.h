/*
 * OpenBOR multi-engine libretro core - engine version detection.
 */
#ifndef OB_DETECT_H
#define OB_DETECT_H

#include <stdio.h>

#define OB_DETECT_MAX_ENGINES  64
#define OB_DETECT_MAX_EXAMPLES 10
#define OB_DETECT_EXAMPLE_LEN  192
#define OB_DETECT_MAX_FEATURES  24
#define OB_DETECT_FEATURE_LEN   32

typedef struct
{
    int build;                                  /* upstream build id */
    char name[32];                              /* engine option name */
    int unknown_count;                          /* commands/properties/functions unknown */
    int fatal_risk;                             /* unknown script functions (abort load) */
    int unknown_by_category[8];                 /* see detect.c CAT_* */
    char examples[OB_DETECT_MAX_EXAMPLES][OB_DETECT_EXAMPLE_LEN];
    int example_count;
    char features[OB_DETECT_MAX_FEATURES][OB_DETECT_FEATURE_LEN];
    int feature_count;
} ob_engine_analysis;

typedef struct
{
    int log_build;
    int exe_build;
    int name_tag;
    int override_build;               /* explicit per-game .ini / .anybor */
    char log_source[256];
    char exe_source[256];
    char name_source[128];
    char override_source[256];
} ob_detect_hints;

typedef struct
{
    char source[1024];
    int is_folder;
    int files_scanned;                          /* text + script files read */
    int text_files;
    int script_files;
    int tokens;
    int webm_files;
    int fab_calls;

    ob_detect_hints hints;

    int engine_count;
    ob_engine_analysis engines[OB_DETECT_MAX_ENGINES];

    int recommended_build;
    int recommended_index;
    char recommended_name[32];
    int confidence;                             /* 0..100 */
    char reason[512];
    char error[256];
} ob_detect_report;

/* Analyses a .pak or an unpacked game folder. ids/names are oldest build
 * first; names may be NULL. hint_path supplies the nearby Logs/OpenBOR exe
 * and the file/folder name used for hints (NULL = use path). */
int ob_detect_analyze(const char *path, const char *hint_path,
                      const int *ids, const char *const *names, int count,
                      ob_detect_report *out);

/* Like ob_detect_analyze, with an additional folder used for content-side
 * hints (for example the extracted game folder inside a ZIP). */
int ob_detect_analyze_hints(const char *path, const char *hint_path,
                            const char *extra_hint_path,
                            const int *ids, const char *const *names, int count,
                            ob_detect_report *out);

/* Collects only the nearby log/exe/file-name hints (used by the batch mode
 * when a game folder stores its pak in Paks/). */
void ob_detect_collect_hints(const char *path, const char *hint_path, ob_detect_hints *out);

/* Routes a declared build hint (log / executable / file-name Build tag)
 * through the engine aliases and AnyBOR-style ranges (6391..6412 -> 6391,
 * 7531..7533 -> 7530, 7556 -> 7555, newer-than-newest -> newest available).
 * Returns the engine build to try, or 0 when the ordinary exact / nearest
 * rules apply. */
int ob_detect_route_build(int build, const int *ids, int count);

/* Oldest-engine-on-tie rule for --auto-legacy (detect.c global, applies to
 * the next calls). The default is the newest engine on a tie. */
void ob_detect_set_legacy(int legacy);
int ob_detect_get_legacy(void);

typedef struct
{
    int version;        /* chosen engine id, -1 if unknown */
    char reason[256];   /* human readable explanation (for the log) */
    int webm_files;     /* number of .webm videos in the pak */
    int fab_calls;      /* script calls of FAB extensions (fab_*, old sab_*): needs 8025_webm */
} ob_detect_result;

/* Non-zero when a game (.pak or folder) is made for the LNS fork of build
 * 6330: a character file uses the LNS-only model command "selectcol", and no
 * log, executable or engine= hint names another build. */
int ob_detect_is_lns(const char *path, const char *hint_path);

/* Inspects the .pak and picks the most suitable engine among `ids`
 * (sorted oldest first). */
void ob_detect_version(const char *pak_path, const int *ids, int count, ob_detect_result *out);

/* Engine detection with separate primary hints (original zip/folder path) and
 * additional content-side hint folder (extracted game root). */
void ob_detect_version_hints(const char *pak_path, const char *hint_path,
                             const char *extra_hint_path,
                             const int *ids, int count, ob_detect_result *out);

/* --list-characters: prints a JSON object with every playable (type player)
 * model from data/models.txt and its model file. Reads a .pak or a folder. */
int ob_list_characters(const char *path, FILE *out);

#endif
