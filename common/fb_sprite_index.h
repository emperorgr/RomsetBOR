/*
 * Hash index over the file names of sprite_map[], used by loadsprite().
 *
 * Included once by each engine's openbor.c, after openbor.h. Everything here
 * is per engine. The engine defines FB_SPRITE_INDEX_OOM(msg) first: its own
 * fatal error call, whose name differs between engines.
 *
 * The index gives the same answers as a linear scan of sprite_map[] with
 * stricmp(): the entries of one name are visited in ascending index order.
 * Entries appended to sprite_map[] are picked up at the next lookup. Code that
 * changes a node's file name sets fb_sprite_index_dirty, and freesprites()
 * calls fb_sprite_index_free().
 *
 * Plain malloc/realloc and static variables, so that save states capture the
 * index together with sprite_map[].
 */
#ifndef FB_SPRITE_INDEX_H
#define FB_SPRITE_INDEX_H

#include <ctype.h>

/* set by openborscript.c after it changes a sprite's file name */
int fb_sprite_index_dirty = 0;

typedef struct
{
    unsigned int hash;
    int next;           /* next entry of the same bucket, or -1 */
} fb_sprite_entry;

typedef struct
{
    int first;
    int last;
} fb_sprite_bucket;

static fb_sprite_entry *fb_si_entries;  /* one per sprite_map[] index */
static fb_sprite_bucket *fb_si_buckets;
static unsigned int fb_si_capacity;     /* entries allocated */
static unsigned int fb_si_nbuckets;     /* a power of two */
static unsigned int fb_si_count;        /* sprite_map[] entries indexed */

static void fb_sprite_index_free(void)
{
    free(fb_si_entries);
    free(fb_si_buckets);
    fb_si_entries = NULL;
    fb_si_buckets = NULL;
    fb_si_capacity = fb_si_nbuckets = fb_si_count = 0;
    fb_sprite_index_dirty = 0;
}

/* FNV-1a over the name, folded the way stricmp() compares it */
static unsigned int fb_sprite_index_hash(const char *name)
{
    unsigned int h = 2166136261u;
    while(*name)
    {
        h = (h ^ (unsigned char)tolower((unsigned char)*name++)) * 16777619u;
    }
    return h;
}

static void fb_sprite_index_link(int i)
{
    fb_sprite_bucket *b = &fb_si_buckets[fb_si_entries[i].hash & (fb_si_nbuckets - 1)];
    fb_si_entries[i].next = -1;
    if(b->first < 0)
    {
        b->first = i;
    }
    else
    {
        fb_si_entries[b->last].next = i;
    }
    b->last = i;
}

/* brings the index up to date with the first "count" entries of sprite_map[] */
static void fb_sprite_index_update(const s_sprite_map *map, unsigned int count)
{
    unsigned int i, size;

    if(fb_sprite_index_dirty || count < fb_si_count)
    {
        fb_sprite_index_free();
    }
    if(!map)
    {
        fb_sprite_index_free();
        return;
    }
    if(count > fb_si_capacity)
    {
        size = fb_si_capacity ? fb_si_capacity : 1024;
        while(size < count)
        {
            size *= 2;
        }
        fb_si_entries = realloc(fb_si_entries, sizeof(*fb_si_entries) * size);
        free(fb_si_buckets);
        fb_si_buckets = malloc(sizeof(*fb_si_buckets) * size);
        if(!fb_si_entries || !fb_si_buckets)
        {
            FB_SPRITE_INDEX_OOM("Out Of Memory!  Failed to create the sprite index\n");
        }
        fb_si_capacity = fb_si_nbuckets = size;
        /* all bytes 0xFF: first = last = -1 */
        memset(fb_si_buckets, 0xFF, sizeof(*fb_si_buckets) * size);
        for(i = 0; i < fb_si_count; i++)
        {
            if(map[i].node)
            {
                fb_sprite_index_link(i);
            }
        }
    }
    for(i = fb_si_count; i < count; i++)
    {
        if(map[i].node)
        {
            fb_si_entries[i].hash = fb_sprite_index_hash(map[i].node->filename);
            fb_sprite_index_link(i);
        }
        else
        {
            fb_si_entries[i].hash = 0;
            fb_si_entries[i].next = -1;
        }
    }
    fb_si_count = count;
}

/* the first index >= 0 named "filename" from "i" on along a chain, or -1 */
static int fb_sprite_index_match(const s_sprite_map *map, int i, unsigned int hash, const char *filename)
{
    while(i >= 0 && (fb_si_entries[i].hash != hash || stricmp(map[i].node->filename, filename) != 0))
    {
        i = fb_si_entries[i].next;
    }
    return i;
}

#endif
