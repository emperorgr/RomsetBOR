/*
 * RomsetBOR - facts about the module (core or program) this code is part of,
 * used to decide whether a libretro save state can be loaded.
 */
#ifndef FB_MODULE_ID_H
#define FB_MODULE_ID_H

#include <stdint.h>

/* Address the module is loaded at (0 if it cannot be found). */
uint64_t fb_module_base(void);

/* A hash of the module's program code (and, on Linux, its constants) and of
 * its layout. Two different builds give different values. 0 on failure. */
uint64_t fb_module_build_id(void);

/* Non-zero when this code runs from a shared library (a libretro core), zero
 * when it is linked into the program itself (the standalone). */
int fb_module_is_library(void);

#endif
