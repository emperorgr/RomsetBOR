/*
 * RomsetBOR - save states, rewind and engine memory arena.
 *
 * The engine runs on a libco coroutine whose stack lives inside a fixed
 * virtual-address arena; allocations made by the active engine (and the
 * libraries it calls) are served from the same arena.  A snapshot is the
 * engine's .data/.bss sections, the live coroutine stack slice and the
 * arena heap.  Pointers inside those bytes stay valid across a restart of
 * the standalone program because the arena and (with ASLR disabled) the
 * module sections live at the same addresses.
 *
 * The design follows the ideas of AnyBOR (BSD-3-Clause, retrodiv):
 * module writable sections + complete heap + live stack, format/engine/pak
 * identity checks, and handle fixups after restoring bytes.  The allocator
 * and container here are RomsetBOR's own implementation.
 */

#ifndef FB_SAVESTATE_H
#define FB_SAVESTATE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FB_STATE_SLOTS        10
#define FB_STATE_VERSION      2u
#define FB_STATE_MAGIC        0x31544252u /* "RBT1" */
#define FB_STATE_FILE_MAGIC   0x31545352u /* "RST1" */
#define FB_STATE_MAX_REGIONS  8
#define FB_STATE_MAX_ERR      256
#define FB_STATE_CONTEXT_SIZE 2048
#define FB_STATE_LIVE_FD_MAX  256

/* Arena / coroutine stack controls (called by the libretro core layer). */
void fb_state_arena_init(void);
int  fb_state_arena_ready(void);
void fb_state_arena_enter_engine(void);
void fb_state_arena_leave_engine(void);
void fb_state_arena_stack_request(unsigned size);
void fb_state_arena_stack_release(void);
void *fb_state_arena_stack_base(void);
unsigned fb_state_arena_stack_total(void);

/* Engine bindings.  `region` enumerates writable engine ranges; `preserve`
 * and `fixup` save/repair process-owned OS handles (FILE*, pack fds) around
 * a restore; `stack_handle` is the libco coroutine handle. */
typedef int  (*fb_state_region_fn)(int index, void **lo, void **hi);
typedef void (*fb_state_preserve_fn)(void *ctx, int ctx_size);
typedef int  (*fb_state_fixup_fn)(void *ctx);
typedef const char *(*fb_state_block_reason_fn)(void);
/* See ob_engine: set after fb_state_bind; either may be NULL. */
void fb_state_set_video_hooks(void (*suspend)(void), int (*looping)(void));
typedef uint64_t (*fb_state_clock_get_fn)(void);
typedef void     (*fb_state_clock_set_fn)(uint64_t clock);

int fb_state_bind(const char *engine_id, const char *saves_dir,
                  const char *pak_path, uint64_t pak_hash, uint64_t pak_size,
                  fb_state_region_fn region,
                  fb_state_preserve_fn preserve,
                  fb_state_fixup_fn fixup,
                  void *stack_handle, unsigned stack_total,
                  fb_state_block_reason_fn block_reason,
                  fb_state_clock_get_fn clock_get,
                  fb_state_clock_set_fn clock_set);
void fb_state_unbind(void);
int fb_state_supported(void);
const char *fb_state_saves_dir(void);
/* Tell save states how to compute the content hash lazily (at the first
 * save/load or rewind capture) instead of hashing every game at startup. */
void fb_state_set_content_source(const char *input_path, const char *resolved_path,
                                 int is_folder, int from_zip);
uint64_t fb_state_pak_hash_file(const char *path, uint64_t *size_out);
int fb_state_hash_path(const char *path, uint64_t *hash, uint64_t *size);
void fb_state_bind_pak_hash(uint64_t hash, uint64_t size);

/* Manual slots (files under the active engine's Saves directory). */
int fb_state_slot_path(int slot, char *out, size_t out_size);
int fb_state_save_slot(int slot, char *err, size_t err_size);
int fb_state_load_slot(int slot, char *err, size_t err_size);
int fb_state_slot_exists(int slot);
int fb_state_save_file(const char *path, char *err, size_t err_size);
int fb_state_load_file(const char *path, char *err, size_t err_size);

/* Rewind history (in memory; only recorded while enabled). */
void fb_state_rewind_set_enabled(int enabled);
int  fb_state_rewind_enabled(void);
void fb_state_rewind_reset(void);
void fb_state_rewind_tick(void);       /* call once per finished engine frame */
int  fb_state_rewind_available(void);
int  fb_state_rewind_step_back(void);  /* restore previous snapshot */
int  fb_state_rewind_depth(void);
void fb_state_rewind_finish_rewind(void); /* drop snapshots ahead of cursor */

/* In-memory states, used by the libretro core (retro_serialize).
 * Format: fb_state_mem_header, the zlib-compressed engine image, zeros. */

/* 1 when this platform and this run can make in-memory states. */
int fb_state_mem_supported(void);
/* The buffer size to report for the loaded game; 0 when unsupported. */
size_t fb_state_mem_size(void);
/* Identifies the folders the engine has open (content and save directory).
 * A state holds those paths, so it is only loaded when they are the same. */
void fb_state_mem_set_paths(uint64_t path_hash);
/* 1 on success; 0 with a message in `err`. `data` is cleared first, so a
 * failed save never leaves an older state behind in the buffer. */
int fb_state_mem_save(void *data, size_t size, char *err, size_t err_size);
/* 1 on success; 0 with a message in `err` and the running game unchanged. */
int fb_state_mem_load(const void *data, size_t size, char *err, size_t err_size);

/* Gives the engine memory back (core unload). Does nothing in a program that
 * links the engines into itself. No engine may be running. */
void fb_state_arena_release(void);

/* Debug/test helpers. */
uint64_t fb_state_arena_used(void);
uint64_t fb_state_arena_heap_used(void);

#ifdef __cplusplus
}
#endif

#endif
