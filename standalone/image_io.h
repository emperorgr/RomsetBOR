/*
 * FartsBOR - PNG IO for --render-preview (libpng 1.6 simplified API).
 */

#ifndef FB_IMAGE_IO_H
#define FB_IMAGE_IO_H

#ifdef __cplusplus
extern "C" {
#endif

/* Loads an image as top-down RGBA8. Caller frees *rgba. */
int fb_load_png_rgba(const char *path, unsigned char **rgba, int *width, int *height);

/* Saves top-down RGBA8. Returns 1 on success. */
int fb_save_png_rgba(const char *path, const unsigned char *rgba, int width, int height);

#ifdef __cplusplus
}
#endif

#endif
