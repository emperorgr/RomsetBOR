/*
 * FartsBOR - PNG IO for --render-preview (libpng 1.6 simplified API).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "png.h"
#include "image_io.h"

int fb_load_png_rgba(const char *path, unsigned char **rgba, int *width, int *height)
{
    png_image image;
    unsigned char *pixels;
    size_t size;

    if (!path || !rgba || !width || !height)
        return 0;
    *rgba = NULL;
    *width = *height = 0;

    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path))
        return 0;
    image.format = PNG_FORMAT_RGBA;
    size = PNG_IMAGE_SIZE(image);
    pixels = (unsigned char *)malloc(size);
    if (!pixels)
    {
        png_image_free(&image);
        return 0;
    }
    if (!png_image_finish_read(&image, NULL, pixels, 0, NULL))
    {
        free(pixels);
        png_image_free(&image);
        return 0;
    }
    *rgba = pixels;
    *width = (int)image.width;
    *height = (int)image.height;
    png_image_free(&image);
    return 1;
}

int fb_save_png_rgba(const char *path, const unsigned char *rgba, int width, int height)
{
    png_image image;

    if (!path || !rgba || width <= 0 || height <= 0)
        return 0;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    image.width = (png_uint_32)width;
    image.height = (png_uint_32)height;
    image.format = PNG_FORMAT_RGBA;
    return png_image_write_to_file(&image, path, 0, rgba, 0, NULL) != 0;
}
