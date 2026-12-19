#ifndef FB_DETECT_BUILD_H
#define FB_DETECT_BUILD_H

/* --detect-build <pak|folder|zip>: print the analysis JSON to stdout. */
int detect_build_run(const char *path, const char *engine_values, int legacy,
                     const char *openbor_root);

/* --detect-build-batch <folder> <out.json>: scan loose paks, game
 * subfolders and single-game zip files, writing one JSON report. */
int detect_build_batch(const char *folder, const char *out_path,
                       const char *engine_values, int legacy,
                       const char *openbor_root);

#endif
