/* FartsBOR per-engine screen-state getter (glue side). */

#ifndef FB_ENGINE_STATE_H
#define FB_ENGINE_STATE_H

#include <stdint.h>
#include "fb_state.h"
#include "fb_savestate.h"

/* Implemented in the engine's openbor.c via fb_state_impl.h. */
int fb_engine_get_state(int *entity_count);

static int glue_get_state(int *entity_count)
{
    return fb_engine_get_state(entity_count);
}

/* Implemented in the engine's openbor.c via fb_state_impl.h. */
int fb_engine_get_capture_info(fb_capture_info *info);

static int glue_get_capture_info(fb_capture_info *info)
{
    return fb_engine_get_capture_info(info);
}

/* RomsetBOR save states: per-engine process-owned handles preserved across
 * a snapshot restore.  Must fit in FB_STATE_CONTEXT_SIZE (2048 bytes). */
typedef struct fb_engine_live_ctx
{
    void *log_file;
    void *script_log;
    int pak_fd;
    int real_pak_fd;
    int saved_fds[16];
    int64_t saved_pos[16];
    int saved_fd_count;
    /* Live packfile descriptors to close after the restored table is read,
     * so a restore does not leak the current session's open handles. */
    int old_handles[FB_STATE_LIVE_FD_MAX];
    int old_handle_count;
} fb_engine_live_ctx;

#endif
