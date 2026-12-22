/*
 * RomsetBOR - save-state hooks of the extra engine builds. Included by an
 * engine's libretro/glue.c; the work on file handles is in
 * fb_state_extra_packfile.h.
 */
#ifndef FB_STATE_EXTRA_GLUE_H
#define FB_STATE_EXTRA_GLUE_H

#include <stdio.h>
#include <string.h>
#include "fb_engine_state.h"

/* fb_state_mark.c */
extern char fb_state_data_begin[], fb_state_data_end[];
extern char fb_state_bss_begin[], fb_state_bss_end[];

extern FILE *openborLog;
extern FILE *scriptLog;

void fb_packfile_state_record(void);
void fb_packfile_state_preserve(fb_engine_live_ctx *ctx);
int  fb_packfile_state_fixup(fb_engine_live_ctx *ctx);

static int glue_state_region(int index, void **lo, void **hi)
{
    if (lo) *lo = NULL;
    if (hi) *hi = NULL;
#ifdef FB_STATE_REGIONS
    if (index == 0)
    {
        /* asked for before the bytes are read: note the open files now */
        fb_packfile_state_record();
        if (lo) *lo = fb_state_data_begin;
        if (hi) *hi = fb_state_data_end;
        return 1;
    }
    if (index == 1)
    {
        if (lo) *lo = fb_state_bss_begin;
        if (hi) *hi = fb_state_bss_end;
        return 1;
    }
#else
    (void)index;
#endif
    return 0;
}

static void glue_state_preserve(void *ctx, int ctx_size)
{
    fb_engine_live_ctx *c = (fb_engine_live_ctx *)ctx;
    if (!c || ctx_size < (int)sizeof(*c))
        return;
    memset(c, 0, sizeof(*c));
    c->log_file = openborLog;
    c->script_log = scriptLog;
    fb_packfile_state_preserve(c);
}

static int glue_state_fixup(void *ctx)
{
    fb_engine_live_ctx *c = (fb_engine_live_ctx *)ctx;
    if (!c)
        return 0;
    openborLog = (FILE *)c->log_file;
    scriptLog = (FILE *)c->script_log;
    return fb_packfile_state_fixup(c);
}

#endif
