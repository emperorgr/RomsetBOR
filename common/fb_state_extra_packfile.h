/*
 * RomsetBOR - save states: open pack files of an extra engine. Included at the
 * end of its packfile.c.
 *
 * A state holds the engine's handle table, but the descriptors in it belong to
 * the process that saved. Before a snapshot the path and position of every
 * open handle are noted in the engine's own memory (so they are part of the
 * state); after a load the files are opened again at those positions. Asking
 * the system for the path means no place that opens a file can be missed.
 */
#ifndef FB_STATE_EXTRA_PACKFILE_H
#define FB_STATE_EXTRA_PACKFILE_H

#if defined(_WIN32)
#include <io.h>
#define FB_XH_SEEK _lseeki64
#else
#include <unistd.h>
#define FB_XH_SEEK lseek
#endif
#include "fb_state_fdpath.h"
#include "fb_engine_state.h"

#define FB_XH_PATH 1024

int fb_filecache_state_get_fd(void);
void fb_filecache_state_set_fd(int fd);

static char fb_xh_path[MAXPACKHANDLES][FB_XH_PATH];
static long long fb_xh_pos[MAXPACKHANDLES];

void fb_packfile_state_record(void)
{
    int i;
    for (i = 0; i < MAXPACKHANDLES; i++)
    {
        fb_xh_path[i][0] = 0;
        fb_xh_pos[i] = 0;
        if (packhandle[i] < 0)
            continue;
        fb_xh_pos[i] = (long long)FB_XH_SEEK(packhandle[i], 0, SEEK_CUR);
        if (fb_xh_pos[i] < 0 || !fb_state_fd_path(packhandle[i], fb_xh_path[i], FB_XH_PATH))
            fb_xh_path[i][0] = 0;       /* a load of this state is refused */
    }
}

void fb_packfile_state_preserve(fb_engine_live_ctx *ctx)
{
    int i;
    ctx->pak_fd = pakfd;
    ctx->real_pak_fd = fb_filecache_state_get_fd();
    ctx->old_handle_count = 0;
    for (i = 0; i < MAXPACKHANDLES; i++)
        if (packhandle[i] >= 0 && ctx->old_handle_count < FB_STATE_LIVE_FD_MAX)
            ctx->old_handles[ctx->old_handle_count++] = packhandle[i];
}

int fb_packfile_state_fixup(fb_engine_live_ctx *ctx)
{
    int i;
    int newfds[MAXPACKHANDLES];

    pakfd = ctx->pak_fd;
    fb_filecache_state_set_fd(ctx->real_pak_fd);
    for (i = 0; i < MAXPACKHANDLES; i++)
        newfds[i] = -1;
    for (i = 0; i < MAXPACKHANDLES; i++)
    {
        if (packhandle[i] < 0)
            continue;
        if (!fb_xh_path[i][0])
            goto fail;
        newfds[i] = open(fb_xh_path[i], O_RDONLY | O_BINARY, 777);
        if (newfds[i] < 0 || FB_XH_SEEK(newfds[i], fb_xh_pos[i], SEEK_SET) < 0)
            goto fail;
    }
    for (i = 0; i < ctx->old_handle_count; i++)
    {
        int old = ctx->old_handles[i];
        if (old >= 0 && old != ctx->pak_fd && old != ctx->real_pak_fd)
            close(old);
    }
    for (i = 0; i < MAXPACKHANDLES; i++)
        if (packhandle[i] >= 0)
            packhandle[i] = newfds[i];
    return 1;

fail:
    for (i = 0; i < MAXPACKHANDLES; i++)
        if (newfds[i] >= 0)
            close(newfds[i]);
    return 0;
}

#endif
