/*
 * FartsBOR startup tracing (temporary, for the Windows crash diagnosis).
 *
 * fb_trace() appends one timestamped line to <dir>/fb_debug.txt and closes
 * the file again after every line, so the tail of the file survives a hard
 * crash. fb_trace_init(NULL) uses the directory of the executable.
 * fb_trace_install_crash_handlers() logs unhandled exceptions (Windows SEH)
 * and fatal signals to the same file.
 */
#ifndef FB_TRACE_H
#define FB_TRACE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Point the log at dir/fb_debug.txt (dir may be NULL: next to the exe).
 * Fails silently (keeps the previous file) if it cannot be opened. */
void fb_trace_init(const char *dir);

/* Write one line; safe to call before fb_trace_init() (uses the exe dir). */
void fb_trace(const char *fmt, ...);

/* SetUnhandledExceptionFilter + SIGSEGV/SIGABRT/SIGFPE/SIGILL handlers. */
void fb_trace_install_crash_handlers(void);

/* Full path of the current trace file (never NULL; "" before init). */
const char *fb_trace_path(void);

/* Close the file (the next fb_trace() reopens it). */
void fb_trace_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* FB_TRACE_H */
