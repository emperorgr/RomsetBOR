/* FartsBOR per-engine screen-state getter (glue side). */

#ifndef FB_ENGINE_STATE_H
#define FB_ENGINE_STATE_H

/* Implemented in the engine's openbor.c via fb_state_impl.h. */
int fb_engine_get_state(int *entity_count);

static int glue_get_state(int *entity_count)
{
    return fb_engine_get_state(entity_count);
}

#endif
