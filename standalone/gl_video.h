/*
 * FartsBOR - OpenGL presentation and libretro GLSL preset chain.
 */

#ifndef FB_GL_VIDEO_H
#define FB_GL_VIDEO_H

#include <stddef.h>
#include <stdint.h>
#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GLV_SCALE_STRETCH 0
#define GLV_SCALE_FIT     1
#define GLV_SCALE_INTEGER 2

#define GLV_ASPECT_ORIGINAL 0
#define GLV_ASPECT_4_3      1
#define GLV_ASPECT_16_9     2
#define GLV_ASPECT_CUSTOM   3

int gl_video_init(SDL_Window *window);
void gl_video_shutdown(void);
int gl_video_ready(void);
const char *gl_video_renderer_name(void);

int gl_video_set_preset(const char *path, char *err, size_t errsz);
void gl_video_set_enabled(int enabled);
int gl_video_enabled(void);
const char *gl_video_current_preset(void);

void gl_video_set_scale_mode(int mode);
void gl_video_set_aspect(int mode, int custom_w, int custom_h);
void gl_video_set_source_size(int width, int height);

void gl_video_present(const uint32_t *argb, int width, int height);
void gl_video_present_overlay(const uint32_t *argb, int width, int height);
void gl_video_end_frame(void);

/* Post-shader output of the last drawn frame, top-down RGBA8. Caller frees. */
int gl_video_capture_rgba(unsigned char **rgba, int *width, int *height);

/* Curated preset cycling (F3). Returns 1 when a preset was applied. */
int gl_video_cycle_preset(char *name, size_t namesz, char *err, size_t errsz);
int gl_video_preset_count(void);
const char *gl_video_preset_name(int index);

/* Offline preview. out_w/out_h <= 0 use the shader chain's own size. */
int gl_video_render_preview(const char *in_png, const char *preset,
                            const char *out_png, int out_w, int out_h);

#ifdef __cplusplus
}
#endif

#endif
