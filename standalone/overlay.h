/*
 * Tiny ARGB overlay helper for the standalone host: a built-in 5x7 font,
 * rectangles and text, presented over the game texture.
 */

#ifndef OB_OVERLAY_H
#define OB_OVERLAY_H

#include <stdint.h>
#include <SDL.h>

typedef struct
{
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    uint32_t *pixels;
    int width;
    int height;
} ob_overlay;

int ob_overlay_init(ob_overlay *ov, SDL_Renderer *renderer);
void ob_overlay_free(ob_overlay *ov);
int ob_overlay_resize(ob_overlay *ov, int width, int height);
void ob_overlay_clear(ob_overlay *ov);
void ob_overlay_rect(ob_overlay *ov, int x, int y, int w, int h, uint32_t argb);
void ob_overlay_text(ob_overlay *ov, int x, int y, const char *text, uint32_t argb, int scale);
int ob_overlay_text_width(const char *text, int scale);
void ob_overlay_present(ob_overlay *ov);

#endif
