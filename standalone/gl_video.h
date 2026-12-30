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
/* F1 menu: window-size ARGB drawn over the whole drawable, nearest filtering. */
void gl_video_present_menu_overlay(const uint32_t *argb, int width, int height);
void gl_video_end_frame(void);

/* Post-shader output of the last drawn frame, top-down RGBA8. Caller frees. */
int gl_video_capture_rgba(unsigned char **rgba, int *width, int *height);


/* Curated preset cycling (F3). Built-in presets first, then the external
 * shaders. Returns 1 when one was applied; entries that fail are skipped.
 * On success err holds why the first skipped entry failed (may be empty). */
int gl_video_cycle_preset(char *name, size_t namesz, char *err, size_t errsz);
int gl_video_preset_count(void);
const char *gl_video_preset_name(int index);

/* External single-pass GLSL shaders: *.glsl files directly in the "shaders"
 * folder next to the exe. Listed sorted by name. Compile errors leave plain
 * scaling in place and are reported through err; they never abort the game. */
int gl_video_shader_rescan(void);                 /* returns the count found */
int gl_video_shader_count(void);
const char *gl_video_shader_name(int index);      /* file name without .glsl, "" if bad index */
int gl_video_shader_select(int index, char *err, size_t errsz); /* -1: none (plain scaling) */
int gl_video_shader_current(void);                /* index loaded, -1 if none or built-in */

/* Parameters (#pragma parameter) of the shader on screen. Indexes are
 * 0..gl_video_param_count()-1. Set values apply from the next frame. */
int gl_video_param_count(void);
const char *gl_video_param_name(int index);
const char *gl_video_param_label(int index);
int gl_video_param_range(int index, float *min, float *max, float *step); /* 1 if range given */
float gl_video_param_default(int index);
float gl_video_param_get(int index);
int gl_video_param_set(int index, float value);   /* clamps to range; 1 on success */

/* Offline preview. out_w/out_h <= 0 use the shader chain's own size. */
int gl_video_render_preview(const char *in_png, const char *preset,
                            const char *out_png, int out_w, int out_h);

#ifdef __cplusplus
}
#endif

#endif
