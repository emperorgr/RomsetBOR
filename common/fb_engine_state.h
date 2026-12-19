/* FartsBOR per-engine screen-state getter (glue side). */

#ifndef FB_ENGINE_STATE_H
#define FB_ENGINE_STATE_H

#include <stdint.h>

/* Implemented in the engine's openbor.c via fb_state_impl.h. */
int fb_engine_get_state(int *entity_count);

static int glue_get_state(int *entity_count)
{
    return fb_engine_get_state(entity_count);
}

/* RomsetBOR save states: per-engine process-owned handles preserved across
 * a snapshot restore.  Must fit in FB_STATE_CONTEXT_SIZE (256 bytes). */
typedef struct fb_engine_live_ctx
{
    void *log_file;
    void *script_log;
    int pak_fd;
    int real_pak_fd;
    int saved_fds[16];
    int64_t saved_pos[16];
    int saved_fd_count;
} fb_engine_live_ctx;

#endif
