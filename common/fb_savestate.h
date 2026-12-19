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
#define FB_STATE_VERSION      1u
#define FB_STATE_MAGIC        0x31544252u /* "RBT1" */
#define FB_STATE_FILE_MAGIC   0x31545352u /* "RST1" */
#define FB_STATE_MAX_REGIONS  8
#define FB_STATE_MAX_ERR      256
#define FB_STATE_CONTEXT_SIZE 256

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

int fb_state_bind(const char *engine_id, const char *saves_dir,
                  const char *pak_path, uint64_t pak_hash, uint64_t pak_size,
                  fb_state_region_fn region,
                  fb_state_preserve_fn preserve,
                  fb_state_fixup_fn fixup,
                  void *stack_handle, unsigned stack_total);
void fb_state_unbind(void);
int fb_state_supported(void);
const char *fb_state_saves_dir(void);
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

/* Debug/test helpers. */
uint64_t fb_state_arena_used(void);
uint64_t fb_state_arena_heap_used(void);

#ifdef __cplusplus
}
#endif

#endif
