/*
 * RomsetBOR --saves-with-game engine hooks.
 *
 * Included by each engine's libretro/libretroport.h (after globals.h).  File
 * operations in the engine and in fb_cheats_impl.h go through these wrappers;
 * when the option is off they call the real libc function.
 */

#ifndef FB_SAVES_ENGINE_H
#define FB_SAVES_ENGINE_H

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

FILE *fb_saves_fopen(const char *path, const char *mode);
int   fb_saves_remove(const char *path);
int   fb_saves_rename(const char *oldpath, const char *newpath);
DIR  *fb_saves_opendir(const char *path);
int   fb_saves_mkdir(const char *path);

#ifdef __cplusplus
}
#endif

/* Do not touch these in common/fb_saves.c (which does not include this). */
#define fopen   fb_saves_fopen
#define opendir fb_saves_opendir
#ifdef _WIN32
#define mkdir(path) fb_saves_mkdir(path)
#else
#define mkdir(path, mode) fb_saves_mkdir(path)
#endif

#endif
