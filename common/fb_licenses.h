/*
 * RomsetBOR - embedded LICENSES.txt text and first-run save-directory copy.
 */

#ifndef FB_LICENSES_H
#define FB_LICENSES_H

#ifdef __cplusplus
extern "C" {
#endif

/* NUL-terminated full licence/notice text embedded in the binaries. */
const char *fb_licenses_text(void);

/* Writes <save_dir>/LICENSES.txt when missing or different from the embedded
 * text.  Returns 1 when the file exists with the current text afterwards. */
int fb_licenses_ensure_file(const char *save_dir);

#ifdef __cplusplus
}
#endif

#endif
