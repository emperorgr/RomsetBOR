#ifndef FB_DETECT_BUILD_H
#define FB_DETECT_BUILD_H

/* --detect-build <pak|folder>: print the analysis JSON to stdout. */
int detect_build_run(const char *path, const char *engine_values, int legacy);

/* --detect-build-batch <folder> <out.json>: scan loose paks and game
 * subfolders (read-only), writing one JSON report. */
int detect_build_batch(const char *folder, const char *out_path,
                       const char *engine_values, int legacy);

#endif
