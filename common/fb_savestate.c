/*
 * RomsetBOR - save states, rewind and engine memory arena.
 *
 * Copyright (c) 2026 Romset Studio / RomsetBOR contributors.
 * Snapshot layout ideas and handle-fixup approach inspired by AnyBOR
 * (Copyright (c) 2026 retrodiv <retrodiv@proton.me>,
 * SPDX-License-Identifier: BSD-3-Clause); see CREDITS.md.
 *
 * This file is BSD-3-Clause (see LICENSE).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <ctype.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define fb_mkdir(p) _mkdir(p)
#else
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#define fb_mkdir(p) mkdir(p, 0777)
#endif

#include <zlib.h>

#include "fb_savestate.h"
#include "fb_engine_state.h"

/* ------------------------------------------------------------------------ */
/* Fixed arena allocator                                                    */
/* ------------------------------------------------------------------------ */

#if defined(_WIN32)
#ifndef _WIN64
#error save states require a 64-bit build
#endif
#define FB_ARENA_BASE ((unsigned char *)(uintptr_t)0x2A000000000ULL)
#elif defined(__aarch64__) || defined(__arm__)
#define FB_ARENA_BASE ((unsigned char *)(uintptr_t)0x2A00000000ULL)
#else
#define FB_ARENA_BASE ((unsigned char *)(uintptr_t)0x2A000000000ULL)
#endif
#define FB_ARENA_MAX      (1536ULL * 1024 * 1024)
#define FB_STACK_RESERVE  (17ULL * 1024 * 1024) /* >= 16 MiB libco stack + slack */
#define FB_HEAP_START     ((unsigned char *)(FB_ARENA_BASE + FB_STACK_RESERVE))
#define FB_PAGE_SIZE      4096u
#define FB_STACK_HEAD     1024u

typedef struct fb_block
{
    uint64_t total;       /* total bytes including this header, 16-byte aligned */
    uint64_t size;        /* usable payload bytes */
    uint64_t prev_total;  /* previous physical block total (0 for first) */
    struct fb_block *prev_free;
    struct fb_block *next_free;
    uint32_t magic;
    uint32_t used;
} fb_block;

#define FB_BLOCK_MAGIC 0x4B4C4246u /* "FBLK" */
#define FB_BLOCK_HDR   ((uint64_t)sizeof(fb_block))

#define FB_NBINS 40
static int      fb_arena_state;       /* 0 uninit, 1 ready, -1 disabled */
static unsigned char *fb_arena_brk;
static unsigned char *fb_arena_committed;
static fb_block *fb_arena_last;
static fb_block *fb_bins[FB_NBINS];
static volatile int fb_arena_lock;
static volatile int fb_engine_active;
static unsigned char *fb_stack_base;
static unsigned   fb_stack_total;
static int        fb_stack_allocated;
static unsigned   fb_stack_pending;

static void fb_lock(void)
{
    while (__atomic_test_and_set(&fb_arena_lock, __ATOMIC_ACQUIRE))
        ;
}
static void fb_unlock(void)
{
    __atomic_clear(&fb_arena_lock, __ATOMIC_RELEASE);
}

static size_t fb_align16(size_t n) { return (n + 15u) & ~(size_t)15u; }

static void *fb_real_malloc(size_t n);
static void *fb_real_calloc(size_t n, size_t s);
static void *fb_real_realloc(void *p, size_t n);
static void  fb_real_free(void *p);

void fb_state_arena_init(void)
{
    if (fb_arena_state)
        return;
    fb_arena_state = -1;
#if defined(_WIN32)
    {
        void *p = VirtualAlloc(FB_ARENA_BASE, FB_ARENA_MAX, MEM_RESERVE, PAGE_NOACCESS);
        if (!p || p != (void *)FB_ARENA_BASE)
            return;
        if (!VirtualAlloc(FB_ARENA_BASE, FB_STACK_RESERVE, MEM_COMMIT, PAGE_READWRITE))
        {
            VirtualFree(FB_ARENA_BASE, FB_ARENA_MAX, MEM_RELEASE);
            return;
        }
        fb_arena_committed = FB_ARENA_BASE + FB_STACK_RESERVE;
    }
#else
    {
        void *p = mmap(FB_ARENA_BASE, FB_ARENA_MAX, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED,
                       -1, 0);
        if (p != (void *)FB_ARENA_BASE)
            return;
        fb_arena_committed = FB_ARENA_BASE + FB_STACK_RESERVE;
    }
#endif
    memset(FB_ARENA_BASE, 0, FB_STACK_RESERVE);
    fb_arena_brk = FB_HEAP_START;
    fb_arena_last = NULL;
    memset(fb_bins, 0, sizeof(fb_bins));
    fb_stack_base = FB_ARENA_BASE;
    fb_stack_total = 0;
    fb_stack_allocated = 0;
    fb_stack_pending = 0;
    fb_arena_state = 1;
}

int fb_state_arena_ready(void)
{
    if (fb_arena_state == 0)
        fb_state_arena_init();
    return fb_arena_state == 1;
}

void fb_state_arena_enter_engine(void) { fb_engine_active = 1; }
void fb_state_arena_leave_engine(void) { fb_engine_active = 0; }

void fb_state_arena_stack_request(unsigned size) { fb_stack_pending = size; }
void fb_state_arena_stack_release(void) { fb_stack_pending = 0; }
void *fb_state_arena_stack_base(void) { return fb_stack_base; }
unsigned fb_state_arena_stack_total(void) { return fb_stack_total; }

static int fb_arena_commit(unsigned char *to)
{
    if (to <= fb_arena_committed)
        return 1;
#if defined(_WIN32)
    if (!VirtualAlloc(fb_arena_committed, (size_t)(to - fb_arena_committed),
                      MEM_COMMIT, PAGE_READWRITE))
        return 0;
#else
    (void)to;
#endif
    fb_arena_committed = to;
    return 1;
}

static int fb_arena_commit_brk(unsigned char *to)
{
    if (to > FB_ARENA_BASE + FB_ARENA_MAX)
        return 0;
    if (to > fb_arena_committed)
    {
        /* Commit in 4 MiB chunks: one VirtualAlloc per small allocation made
         * model loading far too slow on large games. */
        unsigned char *target;
        uintptr_t grow = (uintptr_t)(to - fb_arena_committed);
        if (grow < (4ULL << 20))
            grow = 4ULL << 20;
        target = fb_arena_committed + grow;
        if (target < fb_arena_committed || target > FB_ARENA_BASE + FB_ARENA_MAX)
            target = FB_ARENA_BASE + FB_ARENA_MAX;
        if (!fb_arena_commit(target))
            return 0;
    }
    fb_arena_brk = to;
    return 1;
}

static int fb_bin_for(uint64_t total)
{
    int b = 0;
    total >>= 6;
    while (total > 1 && b < FB_NBINS - 1)
    {
        total >>= 1;
        b++;
    }
    return b;
}

static void fb_free_list_add(fb_block *b)
{
    int bin = fb_bin_for(b->total);
    fb_block *head = fb_bins[bin];
    b->prev_free = NULL;
    b->next_free = head;
    if (head)
        head->prev_free = b;
    fb_bins[bin] = b;
}

static void fb_free_list_remove(fb_block *b)
{
    int bin = fb_bin_for(b->total);
    if (b->prev_free)
        b->prev_free->next_free = b->next_free;
    else if (fb_bins[bin] == b)
        fb_bins[bin] = b->next_free;
    if (b->next_free)
        b->next_free->prev_free = b->prev_free;
    b->prev_free = b->next_free = NULL;
}

static void *fb_arena_malloc_locked(size_t n)
{
    uint64_t need, block_total;
    fb_block *b, *best = NULL;

    if (n > (uint64_t)FB_ARENA_MAX)
        return NULL;
    need = fb_align16((uint64_t)FB_BLOCK_HDR + (n ? n : 1));
    if (need < FB_BLOCK_HDR + 16)
        need = FB_BLOCK_HDR + 16;

    /* segregated first-fit over free blocks */
    {
        int bin;
        for (bin = fb_bin_for(need); bin < FB_NBINS && !best; bin++)
        {
            for (b = fb_bins[bin]; b; b = b->next_free)
            {
                if (b->total >= need)
                {
                    best = b;
                    break;
                }
            }
        }
    }
    if (best)
    {
        b = best;
        if (b->total >= need + FB_BLOCK_HDR + 16)
        {
            fb_block *rest = (fb_block *)((unsigned char *)b + need);
            fb_block *next_phys;
            uint64_t old_total = b->total;
            rest->total = old_total - need;
            rest->size = rest->total - FB_BLOCK_HDR;
            rest->prev_total = need;
            rest->prev_free = rest->next_free = NULL;
            rest->magic = FB_BLOCK_MAGIC;
            rest->used = 0;
            next_phys = (fb_block *)((unsigned char *)rest + rest->total);
            if ((unsigned char *)next_phys < fb_arena_brk)
                next_phys->prev_total = rest->total;
            else
                fb_arena_last = rest;
            fb_free_list_remove(b);
            b->total = need;
            fb_free_list_add(rest);
        }
        else
        {
            fb_free_list_remove(b);
        }
        b->size = n;
        b->magic = FB_BLOCK_MAGIC;
        b->used = 1;
        b->prev_free = b->next_free = NULL;
        return (void *)((unsigned char *)b + FB_BLOCK_HDR);
    }

    block_total = need;
    if ((uint64_t)((unsigned char *)FB_ARENA_BASE + FB_ARENA_MAX - fb_arena_brk) < block_total)
    {
        errno = ENOMEM;
        return NULL;
    }
    if (!fb_arena_commit_brk(fb_arena_brk + block_total))
    {
        errno = ENOMEM;
        return NULL;
    }
    b = (fb_block *)fb_arena_last; /* unused; compute from new brk */
    b = (fb_block *)(fb_arena_brk - block_total);
    b->total = block_total;
    b->size = n;
    b->prev_total = fb_arena_last ? fb_arena_last->total : 0;
    b->prev_free = b->next_free = NULL;
    b->magic = FB_BLOCK_MAGIC;
    b->used = 1;
    fb_arena_last = b;
    return (void *)((unsigned char *)b + FB_BLOCK_HDR);
}

static int fb_ptr_in_arena(const void *p)
{
    uintptr_t a = (uintptr_t)p;
    uintptr_t lo = (uintptr_t)FB_ARENA_BASE;
    uintptr_t hi = (uintptr_t)FB_ARENA_BASE + FB_ARENA_MAX;
    return a >= lo && a < hi;
}

static void fb_arena_free_locked(void *ptr)
{
    fb_block *b, *prev, *next;
    if (!ptr)
        return;
    b = (fb_block *)((unsigned char *)ptr - FB_BLOCK_HDR);
    if (b->magic != FB_BLOCK_MAGIC)
        return;
    if (!b->used)
        return;
    b->used = 0;

    next = (fb_block *)((unsigned char *)b + b->total);
    if ((unsigned char *)next < fb_arena_brk &&
        next->magic == FB_BLOCK_MAGIC && !next->used)
    {
        fb_free_list_remove(next);
        b->total += next->total;
        if (fb_arena_last == next)
            fb_arena_last = b;
        next = (fb_block *)((unsigned char *)b + b->total);
        if ((unsigned char *)next < fb_arena_brk)
            next->prev_total = b->total;
    }
    if (b->prev_total)
    {
        prev = (fb_block *)((unsigned char *)b - b->prev_total);
        if (prev->magic == FB_BLOCK_MAGIC && !prev->used)
        {
            fb_free_list_remove(prev);
            prev->total += b->total;
            if (fb_arena_last == b)
                fb_arena_last = prev;
            next = (fb_block *)((unsigned char *)prev + prev->total);
            if ((unsigned char *)next < fb_arena_brk)
                next->prev_total = prev->total;
            b = prev;
        }
    }
    fb_free_list_add(b);
}

/* Rebuild the free list and last-block pointer from a restored heap image.
 * Also validates every block header before any live bytes are replaced. */
static int fb_heap_validate(const unsigned char *heap, uint64_t len, int rebuild)
{
    uint64_t pos = 0, prev_total = 0, blocks = 0;
    fb_block *last = NULL;
    fb_block *heads[FB_NBINS];
    memset(heads, 0, sizeof(heads));
    while (pos < len)
    {
        fb_block b;
        if (len - pos < FB_BLOCK_HDR)
            return 0;
        memcpy(&b, heap + pos, sizeof(b));
        if (b.magic != FB_BLOCK_MAGIC || b.total < FB_BLOCK_HDR ||
            (b.total & 15u) || b.total > len - pos ||
            b.size > b.total - FB_BLOCK_HDR ||
            b.prev_total != prev_total)
        {
            fprintf(stderr, "[RomsetBOR] state: heap bad block pos=%llu len=%llu magic=%08x total=%llu size=%llu prev=%llu used=%u hdr=%llu\n",
                    (unsigned long long)pos, (unsigned long long)len, b.magic,
                    (unsigned long long)b.total, (unsigned long long)b.size,
                    (unsigned long long)b.prev_total, b.used,
                    (unsigned long long)FB_BLOCK_HDR);
            return 0;
        }
        if (b.used > 1)
            return 0;
        if (rebuild)
        {
            fb_block *dst = (fb_block *)(FB_HEAP_START + pos);
            if (!b.used)
            {
                int bin = fb_bin_for(b.total);
                dst->prev_free = NULL;
                dst->next_free = heads[bin];
                if (heads[bin])
                    heads[bin]->prev_free = dst;
                heads[bin] = dst;
            }
            else
                dst->prev_free = dst->next_free = NULL;
            last = dst;
        }
        prev_total = b.total;
        pos += b.total;
        blocks++;
    }
    if (pos != len || (len && !blocks))
        return 0;
    if (rebuild)
    {
        memcpy(fb_bins, heads, sizeof(fb_bins));
        fb_arena_last = last;
        fb_arena_brk = FB_HEAP_START + len;
    }
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Wrapped libc allocation entry points (--wrap on the link)                */
/* ------------------------------------------------------------------------ */

#if defined(__APPLE__)
/* macOS ld64 does not provide GNU ld's --wrap option. The wrappers below are
 * still compiled (the host links them on Windows/Linux), so provide the
 * __real_* entry points locally; engine allocations stay on the system heap. */
void *__real_malloc(size_t n) { return malloc(n); }
void *__real_calloc(size_t n, size_t s) { return calloc(n, s); }
void *__real_realloc(void *p, size_t n) { return realloc(p, n); }
void  __real_free(void *p) { free(p); }
char *__real_strdup(const char *s) { return strdup(s); }
#else
void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t s);
void *__real_realloc(void *p, size_t n);
void  __real_free(void *p);
char *__real_strdup(const char *s);
#endif

static void *fb_real_malloc(size_t n) { return __real_malloc(n); }
static void *fb_real_calloc(size_t n, size_t s) { return __real_calloc(n, s); }
static void *fb_real_realloc(void *p, size_t n) { return __real_realloc(p, n); }
static void  fb_real_free(void *p) { __real_free(p); }

void *__wrap_malloc(size_t n)
{
    void *p;
    if (fb_stack_pending && fb_state_arena_ready() && n <= FB_STACK_RESERVE - 4096)
    {
        fb_stack_pending = 0;
        fb_stack_base = FB_ARENA_BASE;
        fb_stack_total = (unsigned)n;
        fb_stack_allocated = 1;
        memset(fb_stack_base, 0, n);
        return fb_stack_base;
    }
    if (!fb_engine_active || !fb_state_arena_ready())
        return fb_real_malloc(n);
    fb_lock();
    p = fb_arena_malloc_locked(n);
    fb_unlock();
    if (!p)
        errno = ENOMEM;
    return p;
}

void *__wrap_calloc(size_t n, size_t s)
{
    void *p;
    size_t total;
    if (n && s > (size_t)-1 / n)
    {
        errno = ENOMEM;
        return NULL;
    }
    total = n * s;
    p = __wrap_malloc(total);
    if (p)
        memset(p, 0, total);
    return p;
}

void __wrap_free(void *p)
{
    if (!p)
        return;
    if (p == (void *)fb_stack_base && fb_stack_allocated)
    {
        fb_stack_allocated = 0;
        fb_stack_total = 0;
        return;
    }
    if (fb_ptr_in_arena(p))
    {
        if (!fb_state_arena_ready())
            return;
        fb_lock();
        fb_arena_free_locked(p);
        fb_unlock();
        return;
    }
    fb_real_free(p);
}

void *__wrap_realloc(void *p, size_t n)
{
    void *q;
    if (!p)
        return __wrap_malloc(n);
    if (n == 0)
    {
        __wrap_free(p);
        return NULL;
    }
    if (fb_ptr_in_arena(p))
    {
        fb_block *b;
        size_t old;
        if (!fb_state_arena_ready())
            return NULL;
        fb_lock();
        b = (fb_block *)((unsigned char *)p - FB_BLOCK_HDR);
        old = b->magic == FB_BLOCK_MAGIC ? (size_t)b->size : 0;
        fb_unlock();
        if (n <= old && old - n <= 64)
            return p;
        q = __wrap_malloc(n);
        if (!q)
            return NULL;
        memcpy(q, p, old < n ? old : n);
        __wrap_free(p);
        return q;
    }
    return fb_real_realloc(p, n);
}

char *__wrap_strdup(const char *s)
{
    size_t n;
    char *p;
    if (!s)
        return NULL;
    n = strlen(s) + 1;
    p = (char *)__wrap_malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}

char *__wrap__strdup(const char *s)
{
    return __wrap_strdup(s);
}

uint64_t fb_state_arena_used(void)
{
    if (!fb_state_arena_ready() || !fb_arena_brk)
        return 0;
    return (uint64_t)(fb_arena_brk - FB_ARENA_BASE);
}

uint64_t fb_state_arena_heap_used(void)
{
    uint64_t used = fb_state_arena_used();
    return used > FB_STACK_RESERVE ? used - FB_STACK_RESERVE : 0;
}

/* ------------------------------------------------------------------------ */
/* State metadata and capture                                               */
/* ------------------------------------------------------------------------ */

#pragma pack(push, 1)
typedef struct fb_region_desc
{
    uint64_t addr;
    uint64_t size;
} fb_region_desc;

typedef struct fb_state_meta
{
    uint32_t magic;
    uint32_t version;
    char     engine_id[16];
    uint64_t pak_hash;
    uint64_t pak_size;
    uint64_t arena_base;
    uint64_t arena_used;
    uint64_t heap_off;
    uint64_t heap_len;
    uint64_t stack_base;
    uint64_t stack_total;
    uint64_t stack_sp;
    uint64_t stack_head_len;
    uint64_t stack_live_len;
    uint32_t region_count;
    uint32_t reserved;
    fb_region_desc regions[FB_STATE_MAX_REGIONS];
} fb_state_meta;

typedef struct fb_state_file_header
{
    uint32_t magic;
    uint32_t version;
    char     engine_id[16];
    uint64_t pak_hash;
    uint64_t pak_size;
    uint64_t raw_size;
    uint64_t comp_size;
    uint32_t raw_crc;
    uint32_t comp_crc;
} fb_state_file_header;
#pragma pack(pop)

/* Bound engine information. */
static char     fb_bound_id[16];
static char     fb_bound_saves_dir[1024];
static char     fb_bound_pak[1024];
static uint64_t fb_bound_pak_hash;
static uint64_t fb_bound_pak_size;
static fb_state_region_fn   fb_region_cb;
static fb_state_preserve_fn fb_preserve_cb;
static fb_state_fixup_fn    fb_fixup_cb;
static void    *fb_stack_handle;
static unsigned fb_bound_stack_total;

static void fb_set_err(char *err, size_t err_size, const char *msg)
{
    if (err && err_size)
    {
        snprintf(err, err_size, "%s", msg ? msg : "");
    }
}

int fb_state_supported(void)
{
    return fb_bound_id[0] && fb_region_cb && fb_stack_handle &&
           fb_state_arena_ready() && (void *)fb_stack_base == fb_stack_handle;
}

const char *fb_state_saves_dir(void)
{
    return fb_bound_saves_dir;
}

uint64_t fb_state_pak_hash_file(const char *path, uint64_t *size_out)
{
    uint64_t h = 1469598103934665603ULL;
    uint64_t total = 0;
    unsigned char buf[65536];
    size_t n;
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f)
    {
        if (size_out)
            *size_out = 0;
        return 0;
    }
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
    {
        size_t i;
        total += n;
        for (i = 0; i < n; i++)
        {
            h ^= buf[i];
            h *= 1099511628211ULL;
        }
    }
    fclose(f);
    if (h == 0)
        h = 1;
    if (size_out)
        *size_out = total;
    return h;
}

int fb_state_hash_path(const char *path, uint64_t *hash, uint64_t *size)
{
    if (!path)
        return 0;
    *hash = fb_state_pak_hash_file(path, size);
    return *hash != 0;
}

void fb_state_bind_pak_hash(uint64_t hash, uint64_t size)
{
    fb_bound_pak_hash = hash;
    fb_bound_pak_size = size;
}

int fb_state_bind(const char *engine_id, const char *saves_dir,
                  const char *pak_path, uint64_t pak_hash, uint64_t pak_size,
                  fb_state_region_fn region,
                  fb_state_preserve_fn preserve,
                  fb_state_fixup_fn fixup,
                  void *stack_handle, unsigned stack_total)
{
    fb_state_unbind();
    if (!engine_id || !region || !stack_handle)
        return 0;
    snprintf(fb_bound_id, sizeof(fb_bound_id), "%s", engine_id);
    snprintf(fb_bound_saves_dir, sizeof(fb_bound_saves_dir), "%s",
             saves_dir ? saves_dir : "");
    snprintf(fb_bound_pak, sizeof(fb_bound_pak), "%s", pak_path ? pak_path : "");
    fb_bound_pak_hash = pak_hash;
    fb_bound_pak_size = pak_size;
    fb_region_cb = region;
    fb_preserve_cb = preserve;
    fb_fixup_cb = fixup;
    fb_stack_handle = stack_handle;
    fb_bound_stack_total = stack_total ? stack_total : fb_stack_total;
    return 1;
}

void fb_state_unbind(void)
{
    fb_bound_id[0] = 0;
    fb_bound_saves_dir[0] = 0;
    fb_bound_pak[0] = 0;
    fb_bound_pak_hash = 0;
    fb_bound_pak_size = 0;
    fb_region_cb = NULL;
    fb_preserve_cb = NULL;
    fb_fixup_cb = NULL;
    fb_stack_handle = NULL;
    fb_bound_stack_total = 0;
    fb_state_rewind_reset();
}

/* Collect engine region descriptors and total size. */
static int fb_collect_regions(fb_state_meta *meta)
{
    int i;
    uint64_t total = 0;
    memset(meta->regions, 0, sizeof(meta->regions));
    for (i = 0; i < FB_STATE_MAX_REGIONS; i++)
    {
        void *lo = NULL, *hi = NULL;
        if (!fb_region_cb(i, &lo, &hi))
            break;
        if (!lo || !hi || (uintptr_t)hi <= (uintptr_t)lo)
            return 0;
        meta->regions[i].addr = (uint64_t)(uintptr_t)lo;
        meta->regions[i].size = (uint64_t)((uintptr_t)hi - (uintptr_t)lo);
        total += meta->regions[i].size;
        if (total > (256ULL << 20))
            return 0;
    }
    if (i <= 0 || i >= FB_STATE_MAX_REGIONS)
        return 0;
    meta->region_count = (uint32_t)i;
    return 1;
}

static int fb_fill_meta_dbg(fb_state_meta *meta, const char **why)
{
    *why = "unknown";
    memset(meta, 0, sizeof(*meta));
    meta->magic = FB_STATE_MAGIC;
    meta->version = FB_STATE_VERSION;
    snprintf(meta->engine_id, sizeof(meta->engine_id), "%s", fb_bound_id);
    meta->pak_hash = fb_bound_pak_hash;
    meta->pak_size = fb_bound_pak_size;
    meta->arena_base = (uint64_t)(uintptr_t)FB_ARENA_BASE;
    meta->arena_used = (uint64_t)(fb_arena_brk - FB_ARENA_BASE);
    meta->heap_off = FB_STACK_RESERVE;
    if (meta->arena_used < meta->heap_off) { *why = "arena_used < heap_off"; return 0; }
    meta->heap_len = meta->arena_used - meta->heap_off;
    meta->stack_base = (uint64_t)(uintptr_t)fb_stack_base;
    meta->stack_total = fb_bound_stack_total ? fb_bound_stack_total : fb_stack_total;
    if (fb_stack_handle)
    {
        uint64_t sp = *(uint64_t *)fb_stack_handle;
        if (sp < meta->stack_base || sp > meta->stack_base + meta->stack_total)
        {
            *why = "stack sp outside stack";
            fprintf(stderr, "[RomsetBOR] state: stack sp=0x%llx base=0x%llx total=%llu\n",
                    (unsigned long long)sp, (unsigned long long)meta->stack_base,
                    (unsigned long long)meta->stack_total);
            return 0;
        }
        meta->stack_sp = sp;
        meta->stack_head_len = FB_STACK_HEAD;
        meta->stack_live_len = meta->stack_base + meta->stack_total - sp;
    }
    else { *why = "no stack handle"; return 0; }
    if (meta->stack_total < FB_STACK_HEAD + 64 ||
        meta->stack_head_len > meta->stack_total ||
        meta->stack_live_len > meta->stack_total)
    { *why = "stack metadata invalid"; return 0; }
    if (!fb_collect_regions(meta)) { *why = "collect regions failed"; return 0; }
    if (!fb_heap_validate(FB_HEAP_START, meta->heap_len, 0))
    {
        *why = "heap validation failed";
        fprintf(stderr, "[RomsetBOR] state: heap validate failed len=%llu\n",
                (unsigned long long)meta->heap_len);
        return 0;
    }
    return 1;
}

static int fb_fill_meta(fb_state_meta *meta)
{
    const char *why = NULL;
    if (fb_fill_meta_dbg(meta, &why))
        return 1;
    fprintf(stderr, "[RomsetBOR] state capture unavailable: %s\n", why ? why : "?");
    return 0;
}

/* Return a malloc'd raw image: meta followed by regions, stack head,
 * stack live slice and heap. */
static int fb_capture_raw(fb_state_meta *meta_out, unsigned char **raw_out, size_t *len_out)
{
    fb_state_meta meta;
    unsigned char *raw, *p;
    uint64_t seg_total = 0, total;
    uint32_t i;

    if (!fb_state_supported())
        return 0;
    if (!fb_fill_meta(&meta))
        return 0;
    for (i = 0; i < meta.region_count; i++)
        seg_total += meta.regions[i].size;
    total = sizeof(meta) + seg_total + meta.stack_head_len + meta.stack_live_len + meta.heap_len;
    if (total > (uint64_t)(3ULL * 1024 * 1024 * 1024))
        return 0;
    raw = (unsigned char *)fb_real_malloc((size_t)total);
    if (!raw)
        return 0;
    memcpy(raw, &meta, sizeof(meta));
    p = raw + sizeof(meta);
    for (i = 0; i < meta.region_count; i++)
    {
        memcpy(p, (void *)(uintptr_t)meta.regions[i].addr, (size_t)meta.regions[i].size);
        p += meta.regions[i].size;
    }
    memcpy(p, (void *)(uintptr_t)meta.stack_base, (size_t)meta.stack_head_len);
    p += meta.stack_head_len;
    memcpy(p, (void *)(uintptr_t)meta.stack_sp, (size_t)meta.stack_live_len);
    p += meta.stack_live_len;
    memcpy(p, FB_HEAP_START, (size_t)meta.heap_len);
    p += meta.heap_len;
    if (meta_out)
        *meta_out = meta;
    *raw_out = raw;
    *len_out = (size_t)(p - raw);
    return 1;
}

/* Validate an image and apply it.  Returns 0 on success, -1 on a format
 * error, -2 when the live save selected/loaded did not commit cleanly. */
static int fb_apply_meta(const fb_state_meta *meta, const unsigned char *payload,
                         size_t payload_len, char *err, size_t err_size)
{
    fb_state_meta cur;
    uint64_t seg_total = 0, need;
    uint32_t i;
    unsigned char live_ctx[FB_STATE_CONTEXT_SIZE];
    const unsigned char *p = payload;

    if (meta->magic != FB_STATE_MAGIC || meta->version != FB_STATE_VERSION)
    {
        fb_set_err(err, err_size, "Unsupported save state format");
        return -1;
    }
    if (strncmp(meta->engine_id, fb_bound_id, sizeof(meta->engine_id)) != 0)
    {
        char m[160];
        snprintf(m, sizeof(m), "Save state is for engine %.15s, current engine is %.15s",
                 meta->engine_id, fb_bound_id);
        fb_set_err(err, err_size, m);
        return -1;
    }
    if (meta->pak_hash != fb_bound_pak_hash || meta->pak_size != fb_bound_pak_size)
    {
        fb_set_err(err, err_size, "Save state belongs to a different pak file");
        return -1;
    }
    if (!fb_fill_meta(&cur))
    {
        fb_set_err(err, err_size, "Current engine state is unavailable");
        return -1;
    }
    if (meta->arena_base != cur.arena_base || meta->arena_base != (uint64_t)(uintptr_t)FB_ARENA_BASE)
    {
        fb_set_err(err, err_size, "Save state arena address differs");
        return -1;
    }
    if (meta->region_count != cur.region_count)
    {
        fb_set_err(err, err_size, "Save state was saved by a different build (layout differs)");
        return -1;
    }
    for (i = 0; i < meta->region_count; i++)
    {
        seg_total += meta->regions[i].size;
        if (meta->regions[i].addr != cur.regions[i].addr ||
            meta->regions[i].size != cur.regions[i].size)
        {
            fb_set_err(err, err_size,
                       "Save state was saved by a different build or address (module address differs)");
            return -1;
        }
    }
    if (meta->heap_off != FB_STACK_RESERVE || meta->heap_len > FB_ARENA_MAX - FB_STACK_RESERVE ||
        meta->arena_used != meta->heap_off + meta->heap_len)
    {
        fb_set_err(err, err_size, "Save state heap layout is invalid");
        return -1;
    }
    if (meta->stack_base != cur.stack_base || meta->stack_total != cur.stack_total ||
        meta->stack_sp < meta->stack_base || meta->stack_sp > meta->stack_base + meta->stack_total ||
        meta->stack_head_len != FB_STACK_HEAD || meta->stack_head_len > meta->stack_total ||
        meta->stack_live_len != meta->stack_base + meta->stack_total - meta->stack_sp ||
        meta->stack_live_len > meta->stack_total)
    {
        fb_set_err(err, err_size, "Save state coroutine stack does not match this build");
        return -1;
    }
    need = sizeof(*meta) + seg_total + meta->stack_head_len + meta->stack_live_len + meta->heap_len;
    if (need - sizeof(*meta) != payload_len)
    {
        fb_set_err(err, err_size, "Save state is truncated or corrupt");
        return -1;
    }
    if (!fb_heap_validate(p + seg_total + meta->stack_head_len + meta->stack_live_len,
                          meta->heap_len, 0))
    {
        fb_set_err(err, err_size, "Save state heap is corrupt");
        return -1;
    }

    /* Preflight passed.  Save current process handles, then overwrite. */
    if (fb_preserve_cb)
    {
        memset(live_ctx, 0, sizeof(live_ctx));
        fb_preserve_cb(live_ctx, (int)sizeof(live_ctx));
    }
    if (!fb_arena_commit_brk(FB_ARENA_BASE + meta->arena_used))
    {
        fb_set_err(err, err_size, "Not enough memory to restore save state");
        return -1;
    }
    for (i = 0; i < meta->region_count; i++)
    {
        memcpy((void *)(uintptr_t)meta->regions[i].addr, p, (size_t)meta->regions[i].size);
        p += meta->regions[i].size;
    }
    memcpy((void *)(uintptr_t)meta->stack_base, p, (size_t)meta->stack_head_len);
    p += meta->stack_head_len;
    memcpy((void *)(uintptr_t)meta->stack_sp, p, (size_t)meta->stack_live_len);
    p += meta->stack_live_len;
    memcpy(FB_HEAP_START, p, (size_t)meta->heap_len);
    p += meta->heap_len;
    if (!fb_heap_validate(FB_HEAP_START, meta->heap_len, 1))
    {
        fb_set_err(err, err_size, "Save state heap rebuild failed");
        return -1;
    }
    if (fb_fixup_cb && !fb_fixup_cb(live_ctx))
    {
        fb_set_err(err, err_size, "Save state handle repair failed");
        return -1;
    }
    return 0;
}

static int fb_apply_raw(const unsigned char *raw, size_t len, char *err, size_t err_size)
{
    fb_state_meta meta;
    if (!raw || len < sizeof(meta))
    {
        fb_set_err(err, err_size, "Save state is truncated");
        return -1;
    }
    memcpy(&meta, raw, sizeof(meta));
    return fb_apply_meta(&meta, raw + sizeof(meta), len - sizeof(meta), err, err_size);
}

/* ------------------------------------------------------------------------ */
/* Slot files                                                               */
/* ------------------------------------------------------------------------ */

int fb_state_slot_path(int slot, char *out, size_t out_size)
{
    if (!fb_bound_saves_dir[0] || slot < 1 || slot > FB_STATE_SLOTS)
        return 0;
    snprintf(out, out_size, "%sstate_slot_%02d.rbst", fb_bound_saves_dir, slot);
    return 1;
}

int fb_state_slot_exists(int slot)
{
    char path[1200];
    FILE *f;
    if (!fb_state_slot_path(slot, path, sizeof(path)))
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

int fb_state_save_file(const char *path, char *err, size_t err_size)
{
    fb_state_meta meta;
    unsigned char *raw = NULL;
    size_t raw_len = 0;
    uLongf comp_len;
    unsigned char *comp = NULL;
    fb_state_file_header fh;
    FILE *f;

    if (err && err_size)
        err[0] = 0;
    if (!fb_state_supported())
    {
        fb_set_err(err, err_size, "Save states are not available for this engine");
        return 0;
    }
    if (!fb_capture_raw(&meta, &raw, &raw_len))
    {
        fb_set_err(err, err_size, "Could not capture engine state");
        return 0;
    }
    comp_len = compressBound((uLong)raw_len);
    comp = (unsigned char *)fb_real_malloc((size_t)comp_len);
    if (!comp)
    {
        fb_real_free(raw);
        fb_set_err(err, err_size, "Out of memory saving state");
        return 0;
    }
    if (compress2(comp, &comp_len, raw, (uLong)raw_len, 1) != Z_OK)
    {
        fb_real_free(comp);
        fb_real_free(raw);
        fb_set_err(err, err_size, "State compression failed");
        return 0;
    }
    memset(&fh, 0, sizeof(fh));
    fh.magic = FB_STATE_FILE_MAGIC;
    fh.version = FB_STATE_VERSION;
    memcpy(fh.engine_id, meta.engine_id, sizeof(fh.engine_id));
    fh.pak_hash = meta.pak_hash;
    fh.pak_size = meta.pak_size;
    fh.raw_size = raw_len;
    fh.comp_size = comp_len;
    fh.raw_crc = (uint32_t)crc32(0, raw, (uInt)raw_len);
    fh.comp_crc = (uint32_t)crc32(0, comp, (uInt)comp_len);
    f = fopen(path, "wb");
    if (!f)
    {
        fb_real_free(comp);
        fb_real_free(raw);
        fb_set_err(err, err_size, "Cannot open save state file for writing");
        return 0;
    }
    if (fwrite(&fh, 1, sizeof(fh), f) != sizeof(fh) ||
        fwrite(comp, 1, (size_t)comp_len, f) != (size_t)comp_len ||
        fflush(f) != 0)
    {
        fclose(f);
        fb_real_free(comp);
        fb_real_free(raw);
        fb_set_err(err, err_size, "Could not write save state file");
        return 0;
    }
    fclose(f);
    fb_real_free(comp);
    fb_real_free(raw);
    return 1;
}

int fb_state_save_slot(int slot, char *err, size_t err_size)
{
    char path[1200];
    if (!fb_state_slot_path(slot, path, sizeof(path)))
    {
        fb_set_err(err, err_size, "Save states are not available");
        return 0;
    }
    return fb_state_save_file(path, err, err_size);
}

int fb_state_load_file(const char *path, char *err, size_t err_size)
{
    fb_state_file_header fh;
    unsigned char *comp = NULL, *raw = NULL;
    uLongf out_len;
    FILE *f;
    long fsize;
    int rc;

    if (err && err_size)
        err[0] = 0;
    if (!fb_state_supported())
    {
        fb_set_err(err, err_size, "Save states are not available for this engine");
        return 0;
    }
    f = fopen(path, "rb");
    if (!f)
    {
        fb_set_err(err, err_size, "Save state slot is empty");
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (fsize = ftell(f)) < (long)sizeof(fh) ||
        fseek(f, 0, SEEK_SET) != 0 ||
        fread(&fh, 1, sizeof(fh), f) != sizeof(fh))
    {
        fclose(f);
        fb_set_err(err, err_size, "Save state file is corrupt");
        return 0;
    }
    if (fh.magic != FB_STATE_FILE_MAGIC || fh.version != FB_STATE_VERSION)
    {
        fclose(f);
        fb_set_err(err, err_size, "Unsupported save state format");
        return 0;
    }
    if (strncmp(fh.engine_id, fb_bound_id, sizeof(fh.engine_id)) != 0)
    {
        char m[160];
        snprintf(m, sizeof(m), "Save state is for engine %.15s, current engine is %.15s",
                 fh.engine_id, fb_bound_id);
        fclose(f);
        fb_set_err(err, err_size, m);
        return 0;
    }
    if (fh.pak_hash != fb_bound_pak_hash || fh.pak_size != fb_bound_pak_size)
    {
        fclose(f);
        fb_set_err(err, err_size, "Save state belongs to a different pak file");
        return 0;
    }
    if (fh.raw_size < sizeof(fb_state_meta) || fh.raw_size > (uint64_t)(3ULL * 1024 * 1024 * 1024) ||
        fh.comp_size != (uint64_t)(fsize - (long)sizeof(fh)) ||
        fh.comp_size > (uint64_t)(2ULL * 1024 * 1024 * 1024))
    {
        fclose(f);
        fb_set_err(err, err_size, "Save state file is corrupt");
        return 0;
    }
    comp = (unsigned char *)fb_real_malloc((size_t)fh.comp_size);
    raw = (unsigned char *)fb_real_malloc((size_t)fh.raw_size);
    if (!comp || !raw)
    {
        fb_real_free(comp);
        fb_real_free(raw);
        fclose(f);
        fb_set_err(err, err_size, "Out of memory loading state");
        return 0;
    }
    if (fread(comp, 1, (size_t)fh.comp_size, f) != (size_t)fh.comp_size)
    {
        fclose(f);
        fb_real_free(comp);
        fb_real_free(raw);
        fb_set_err(err, err_size, "Save state file is corrupt");
        return 0;
    }
    fclose(f);
    if ((uint32_t)crc32(0, comp, (uInt)fh.comp_size) != fh.comp_crc)
    {
        fb_real_free(comp);
        fb_real_free(raw);
        fb_set_err(err, err_size, "Save state checksum mismatch");
        return 0;
    }
    out_len = (uLongf)fh.raw_size;
    if (uncompress(raw, &out_len, comp, (uLong)fh.comp_size) != Z_OK ||
        out_len != fh.raw_size ||
        (uint32_t)crc32(0, raw, (uInt)fh.raw_size) != fh.raw_crc)
    {
        fb_real_free(comp);
        fb_real_free(raw);
        fb_set_err(err, err_size, "Save state checksum mismatch");
        return 0;
    }
    fb_real_free(comp);
    rc = fb_apply_raw(raw, (size_t)fh.raw_size, err, err_size);
    fb_real_free(raw);
    return rc == 0;
}

int fb_state_load_slot(int slot, char *err, size_t err_size)
{
    char path[1200];
    if (!fb_state_slot_path(slot, path, sizeof(path)))
    {
        fb_set_err(err, err_size, "Save states are not available");
        return 0;
    }
    return fb_state_load_file(path, err, err_size);
}

/* ------------------------------------------------------------------------ */
/* Rewind history with page-shared heap snapshots                           */
/* ------------------------------------------------------------------------ */

typedef struct fb_page
{
    unsigned char data[FB_PAGE_SIZE];
    int ref;
} fb_page;

typedef struct fb_rewind_snap
{
    fb_state_meta meta;
    unsigned char *regions;      /* concatenated region bytes (or segments read from live? saved) */
    unsigned char *stack_head;
    unsigned char *stack_live;
    fb_page **pages;
    uint32_t npages;
} fb_rewind_snap;

#define FB_REWIND_INTERVAL 15u       /* 4 snapshots/sec at 60 fps */
#define FB_REWIND_MAX      12u       /* ~3 seconds */
#define FB_REWIND_MAX_BYTES (192ULL * 1024 * 1024)

static fb_rewind_snap fb_rw[FB_REWIND_MAX];
static unsigned fb_rw_count;
static unsigned fb_rw_cursor;        /* index of current latest shown state */
static unsigned fb_rw_tick;
static int fb_rw_enabled;
static fb_page fb_rw_zero_page;
static uint64_t fb_rw_pool_bytes;

static void fb_page_put(fb_page *p)
{
    if (!p || p == &fb_rw_zero_page)
        return;
    if (--p->ref <= 0)
    {
        fb_rw_pool_bytes -= sizeof(fb_page);
        fb_real_free(p);
    }
}

static void fb_page_get(fb_page *p)
{
    if (p && p != &fb_rw_zero_page)
        p->ref++;
}

static void fb_rw_free_snap(fb_rewind_snap *s)
{
    unsigned i;
    if (s->pages)
    {
        for (i = 0; i < s->npages; i++)
            fb_page_put(s->pages[i]);
        fb_real_free(s->pages);
    }
    fb_real_free(s->regions);
    fb_real_free(s->stack_head);
    fb_real_free(s->stack_live);
    memset(s, 0, sizeof(*s));
}

void fb_state_rewind_reset(void)
{
    unsigned i;
    for (i = 0; i < fb_rw_count; i++)
        fb_rw_free_snap(&fb_rw[i]);
    fb_rw_count = 0;
    fb_rw_cursor = 0;
    fb_rw_tick = 0;
    fb_rw_pool_bytes = 0;
}

void fb_state_rewind_set_enabled(int enabled)
{
    if (enabled == fb_rw_enabled)
        return;
    fb_rw_enabled = enabled ? 1 : 0;
    if (!fb_rw_enabled)
        fb_state_rewind_reset();
}

int fb_state_rewind_enabled(void)
{
    return fb_rw_enabled;
}

static int fb_rw_drop_oldest(void)
{
    unsigned i;
    if (!fb_rw_count)
        return 0;
    fb_rw_free_snap(&fb_rw[0]);
    for (i = 1; i < fb_rw_count; i++)
        fb_rw[i - 1] = fb_rw[i];
    memset(&fb_rw[fb_rw_count - 1], 0, sizeof(fb_rw[0]));
    fb_rw_count--;
    if (fb_rw_cursor > 0)
        fb_rw_cursor--;
    return 1;
}

static int fb_rw_capture(void)
{
    fb_state_meta meta;
    fb_rewind_snap s;
    uint64_t seg_total = 0;
    uint32_t i;
    fb_page **prev_pages = NULL;
    uint32_t prev_npages = 0;

    if (!fb_state_supported())
        return 0;
    if (!fb_fill_meta(&meta))
        return 0;
    memset(&s, 0, sizeof(s));
    s.meta = meta;
    for (i = 0; i < meta.region_count; i++)
        seg_total += meta.regions[i].size;
    s.regions = (unsigned char *)fb_real_malloc((size_t)(seg_total ? seg_total : 1));
    s.stack_head = (unsigned char *)fb_real_malloc((size_t)meta.stack_head_len);
    s.stack_live = (unsigned char *)fb_real_malloc((size_t)(meta.stack_live_len ? meta.stack_live_len : 1));
    s.npages = (uint32_t)((meta.heap_len + FB_PAGE_SIZE - 1) / FB_PAGE_SIZE);
    s.pages = s.npages ? (fb_page **)fb_real_malloc((size_t)s.npages * sizeof(fb_page *)) : NULL;
    if (!s.regions || !s.stack_head || !s.stack_live || (s.npages && !s.pages))
    {
        fb_rw_free_snap(&s);
        return 0;
    }
    {
        unsigned char *p = s.regions;
        for (i = 0; i < meta.region_count; i++)
        {
            memcpy(p, (void *)(uintptr_t)meta.regions[i].addr, (size_t)meta.regions[i].size);
            p += meta.regions[i].size;
        }
    }
    memcpy(s.stack_head, (void *)(uintptr_t)meta.stack_base, (size_t)meta.stack_head_len);
    if (meta.stack_live_len)
        memcpy(s.stack_live, (void *)(uintptr_t)meta.stack_sp, (size_t)meta.stack_live_len);

    if (fb_rw_count && fb_rw_cursor < fb_rw_count)
    {
        prev_pages = fb_rw[fb_rw_cursor].pages;
        prev_npages = fb_rw[fb_rw_cursor].npages;
    }

    for (i = 0; i < s.npages; i++)
    {
        const unsigned char *cur = FB_HEAP_START + (uint64_t)i * FB_PAGE_SIZE;
        size_t bytes = (size_t)(meta.heap_len - (uint64_t)i * FB_PAGE_SIZE);
        if (bytes > FB_PAGE_SIZE)
            bytes = FB_PAGE_SIZE;
        if (bytes < FB_PAGE_SIZE)
        {
            /* last partial page: compare full page with zero tail */
            unsigned char tmp[FB_PAGE_SIZE];
            memset(tmp, 0, sizeof(tmp));
            memcpy(tmp, cur, bytes);
            if (prev_pages && i < prev_npages &&
                memcmp(tmp, prev_pages[i]->data, FB_PAGE_SIZE) == 0)
            {
                s.pages[i] = prev_pages[i];
                fb_page_get(s.pages[i]);
                continue;
            }
            {
                size_t j;
                int nonzero = 0;
                for (j = 0; j < bytes; j++)
                    if (cur[j]) { nonzero = 1; break; }
                if (!nonzero)
                {
                    s.pages[i] = &fb_rw_zero_page;
                    continue;
                }
            }
            {
                fb_page *pg = (fb_page *)fb_real_malloc(sizeof(fb_page));
                if (!pg)
                    goto fail;
                memcpy(pg->data, tmp, FB_PAGE_SIZE);
                pg->ref = 1;
                fb_rw_pool_bytes += sizeof(fb_page);
                s.pages[i] = pg;
            }
            continue;
        }
        if (prev_pages && i < prev_npages &&
            memcmp(cur, prev_pages[i]->data, FB_PAGE_SIZE) == 0)
        {
            s.pages[i] = prev_pages[i];
            fb_page_get(s.pages[i]);
            continue;
        }
        {
            size_t j;
            int nonzero = 0;
            for (j = 0; j < FB_PAGE_SIZE; j++)
                if (cur[j]) { nonzero = 1; break; }
            if (!nonzero)
            {
                s.pages[i] = &fb_rw_zero_page;
                continue;
            }
        }
        {
            fb_page *pg = (fb_page *)fb_real_malloc(sizeof(fb_page));
            if (!pg)
                goto fail;
            memcpy(pg->data, cur, FB_PAGE_SIZE);
            pg->ref = 1;
            fb_rw_pool_bytes += sizeof(fb_page);
            s.pages[i] = pg;
        }
    }

    /* Drop any history ahead of the cursor (we resumed play from a rewind), then
     * append; if full drop oldest. */
    while (fb_rw_count > fb_rw_cursor + 1)
    {
        fb_rw_free_snap(&fb_rw[fb_rw_count - 1]);
        fb_rw_count--;
    }
    if (fb_rw_count >= FB_REWIND_MAX)
        fb_rw_drop_oldest();
    while (fb_rw_count && fb_rw_pool_bytes > FB_REWIND_MAX_BYTES && fb_rw_count > 1)
        fb_rw_drop_oldest();
    fb_rw[fb_rw_count++] = s;
    fb_rw_cursor = fb_rw_count - 1;
    return 1;

fail:
    fb_rw_free_snap(&s);
    return 0;
}

void fb_state_rewind_tick(void)
{
    if (!fb_rw_enabled || !fb_state_supported())
        return;
    if (++fb_rw_tick < FB_REWIND_INTERVAL)
        return;
    fb_rw_tick = 0;
    if (fb_rw_cursor + 1 < fb_rw_count)
        return; /* while rewinding / just restored; next resume captures anew */
    fb_rw_capture();
}

int fb_state_rewind_available(void)
{
    return fb_rw_enabled && fb_rw_cursor > 0;
}

int fb_state_rewind_depth(void)
{
    return (int)fb_rw_cursor;
}

int fb_state_rewind_step_back(void)
{
    fb_rewind_snap *s;
    fb_state_meta *meta;
    unsigned char *regions_p;
    uint32_t i;
    uint64_t seg_total = 0;
    unsigned char live_ctx[FB_STATE_CONTEXT_SIZE];
    char err[128];
    if (!fb_rw_enabled || fb_rw_cursor == 0)
        return 0;
    s = &fb_rw[fb_rw_cursor - 1];
    meta = &s->meta;
    if (!fb_fill_meta(&(fb_state_meta){0}))
        return 0;
    for (i = 0; i < meta->region_count; i++)
        seg_total += meta->regions[i].size;
    (void)seg_total;
    if (fb_preserve_cb)
    {
        memset(live_ctx, 0, sizeof(live_ctx));
        fb_preserve_cb(live_ctx, (int)sizeof(live_ctx));
    }
    if (!fb_arena_commit_brk(FB_ARENA_BASE + meta->arena_used))
        return 0;
    regions_p = s->regions;
    for (i = 0; i < meta->region_count; i++)
    {
        memcpy((void *)(uintptr_t)meta->regions[i].addr, regions_p, (size_t)meta->regions[i].size);
        regions_p += meta->regions[i].size;
    }
    memcpy((void *)(uintptr_t)meta->stack_base, s->stack_head, (size_t)meta->stack_head_len);
    if (meta->stack_live_len)
        memcpy((void *)(uintptr_t)meta->stack_sp, s->stack_live, (size_t)meta->stack_live_len);
    {
        uint64_t off = 0;
        for (i = 0; i < s->npages; i++)
        {
            size_t bytes = (size_t)(meta->heap_len - off);
            if (bytes > FB_PAGE_SIZE)
                bytes = FB_PAGE_SIZE;
            memcpy(FB_HEAP_START + off, s->pages[i]->data, bytes);
            off += bytes;
        }
    }
    if (!fb_heap_validate(FB_HEAP_START, meta->heap_len, 1))
        return 0;
    if (fb_fixup_cb)
    {
        if (!fb_fixup_cb(live_ctx))
        {
            (void)err;
            return 0;
        }
    }
    fb_rw_cursor--;
    return 1;
}

void fb_state_rewind_finish_rewind(void)
{
    while (fb_rw_count > fb_rw_cursor + 1)
    {
        fb_rw_free_snap(&fb_rw[fb_rw_count - 1]);
        fb_rw_count--;
    }
}
