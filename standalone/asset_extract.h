/*
 * FartsBOR - read-only asset extraction from .pak files or unpacked folders.
 */

#ifndef FB_ASSET_EXTRACT_H
#define FB_ASSET_EXTRACT_H

#ifdef __cplusplus
extern "C" {
#endif

/* Exports PNGs and assets.json. Returns 0 on success. */
int asset_extract_run(const char *source, const char *outdir);

#ifdef __cplusplus
}
#endif

#endif
