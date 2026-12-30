/*
 * FartsBOR startup tracing (temporary, for the Windows crash diagnosis).
 * See fb_trace.h.
 */
#include "fb_trace.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <signal.h>
#include <io.h>
#define FB_SEP '\\'
#else
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define FB_SEP '/'
#endif

#define FB_PATH_LEN 2048

static char g_path[FB_PATH_LEN];
static char g_dir[FB_PATH_LEN];
static volatile int g_in_handler;
static int g_enabled;
static int g_initialized;
#ifdef _WIN32
static volatile LONG g_lock;
#endif

#if defined(_WIN32)
static void fb_lock(void)
{
    int i;
    for (i = 0; i < 20000; i++)
        if (InterlockedCompareExchange(&g_lock, 1, 0) == 0)
            return;
    /* give up waiting rather than deadlock a crashing process */
}

static void fb_unlock(void)
{
    InterlockedExchange(&g_lock, 0);
}
#else
static void fb_lock(void) {}
static void fb_unlock(void) {}
#endif

#ifdef _WIN32
static int fb_is_sep(char c)
{
    return c == '/' || c == '\\';
}
#endif

#ifdef _WIN32
static void fb_dirname(const char *path, char *out, size_t out_size)
{
    size_t n;

    if (!path || !path[0] || out_size == 0)
    {
        if (out_size) out[0] = 0;
        return;
    }
    snprintf(out, out_size, "%s", path);
    n = strlen(out);
    while (n > 0 && !fb_is_sep(out[n - 1]))
        n--;
    while (n > 1 && fb_is_sep(out[n - 1]))
        n--;
    if (n == 0)
        snprintf(out, out_size, ".");
    else
        out[n] = 0;
}
#endif

static void fb_exe_dir(char *out, size_t out_size)
{
#ifdef _WIN32
    char exe[FB_PATH_LEN];
    DWORD n = GetModuleFileNameA(NULL, exe, (DWORD)sizeof(exe));
    if (n > 0 && n < sizeof(exe))
    {
        fb_dirname(exe, out, out_size);
        return;
    }
#endif
    snprintf(out, out_size, ".");
}

static void fb_make_dir(const char *dir)
{
#ifdef _WIN32
    char tmp[FB_PATH_LEN];
    size_t i, n;

    snprintf(tmp, sizeof(tmp), "%s", dir);
    n = strlen(tmp);
    for (i = 0; i < n; i++)
    {
        if (fb_is_sep(tmp[i]) && i > 0 && tmp[i - 1] != ':')
        {
            char save = tmp[i];
            tmp[i] = 0;
            CreateDirectoryA(tmp, NULL);
            tmp[i] = save;
        }
    }
    CreateDirectoryA(tmp, NULL);
#else
    mkdir(dir, 0777);
#endif
}

/* DEBUG builds trace by default; release builds only with FB_TRACE set. */
static int fb_trace_wanted(void)
{
#ifdef DEBUG
    return 1;
#else
    const char *e = getenv("ROMSETBOR_TRACE");
    if (!e) e = getenv("FB_TRACE");
    return e && e[0] && strcmp(e, "0") != 0;
#endif
}

static void fb_write_line(const char *line)
{
    FILE *f;

    fb_lock();
#ifdef _WIN32
    f = fopen(g_path, "ab");
#else
    f = fopen(g_path, "a");
#endif
    if (f)
    {
        fputs(line, f);
        fflush(f);
        fclose(f);              /* close after every line: survives a crash */
    }
    fb_unlock();
}

void fb_trace_init(const char *dir)
{
    char base[FB_PATH_LEN];
    char path[FB_PATH_LEN];
    FILE *f;

    g_initialized = 1;
    g_enabled = fb_trace_wanted();
    if (!g_enabled)
    {
        g_path[0] = 0;
        g_dir[0] = 0;
        return;
    }

    if (dir && dir[0])
        snprintf(base, sizeof(base), "%.*s", (int)(sizeof(base) - 16), dir);
    else
        fb_exe_dir(base, sizeof(base));
    base[sizeof(base) - 16] = 0;

    fb_make_dir(base);
    snprintf(path, sizeof(path), "%.*s%c%s", (int)(sizeof(path) - 16), base,
             FB_SEP, "fb_debug.txt");

#ifdef _WIN32
    f = fopen(path, "ab");
#else
    f = fopen(path, "a");
#endif
    if (!f && dir && dir[0])
    {
        /* save dir not writable: keep tracing next to the exe */
        fb_exe_dir(base, sizeof(base));
        base[sizeof(base) - 16] = 0;
        snprintf(path, sizeof(path), "%.*s%c%s", (int)(sizeof(path) - 16), base,
                 FB_SEP, "fb_debug.txt");
#ifdef _WIN32
        f = fopen(path, "ab");
#else
        f = fopen(path, "a");
#endif
    }

    snprintf(g_dir, sizeof(g_dir), "%s", base);
    snprintf(g_path, sizeof(g_path), "%s", path);
    if (f)
        fclose(f);

    fb_trace("---- trace file: %s (dir %s) ----", g_path, g_dir);
}

const char *fb_trace_path(void)
{
    return g_path;
}

void fb_trace_shutdown(void)
{
    g_path[0] = 0;
}

void fb_trace(const char *fmt, ...)
{
    char msg[2048];
    char line[2304];
    va_list ap;
#ifdef _WIN32
    SYSTEMTIME st;
    unsigned tid = (unsigned)GetCurrentThreadId();
#else
    struct timespec ts;
    struct tm tmv;
    unsigned tid = 0;
#endif

    if (!g_initialized)
        fb_trace_init(NULL);
    if (!g_enabled)
        return;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    if (!g_path[0])
        fb_trace_init(NULL);

#ifdef _WIN32
    GetLocalTime(&st);
    snprintf(line, sizeof(line), "%04u-%02u-%02u %02u:%02u:%02u.%03u [%5u] %s\n",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
             st.wMilliseconds, tid, msg);
#else
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tmv);
    snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d.%03ld [%5u] %s\n",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec, ts.tv_nsec / 1000000, tid, msg);
#endif

    fb_write_line(line);
}

#ifdef _WIN32

static void fb_trace_exception(const char *kind, EXCEPTION_POINTERS *ep)
{
    EXCEPTION_RECORD *rec = ep ? ep->ExceptionRecord : NULL;
    CONTEXT *ctx = ep ? ep->ContextRecord : NULL;
    void *addr = rec ? rec->ExceptionAddress : NULL;
    HMODULE mod = NULL;
    char modname[FB_PATH_LEN] = "?";
    ULONG_PTR base = 0;
    unsigned long long ip = 0;

    if (ctx)
    {
#if defined(_M_X64) || defined(__x86_64__)
        ip = (unsigned long long)ctx->Rip;
#elif defined(_M_IX86) || defined(__i386__)
        ip = (unsigned long long)ctx->Eip;
#endif
    }

    if (addr && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)addr, &mod))
    {
        GetModuleFileNameA(mod, modname, (DWORD)sizeof(modname));
        base = (ULONG_PTR)mod;
    }
    else
    {
        HMODULE self = GetModuleHandleA(NULL);
        if (self)
        {
            GetModuleFileNameA(self, modname, (DWORD)sizeof(modname));
            base = (ULONG_PTR)self;
        }
    }

    fb_trace("!!!!! %s: code=0x%08lX addr=%p ip=0x%llX module=%s base=%p offset=0x%llX",
             kind,
             rec ? (unsigned long)rec->ExceptionCode : 0ul,
             addr, ip, modname, (void *)base,
             (unsigned long long)((ULONG_PTR)addr - base));

    if (rec && rec->NumberParameters > 0)
    {
        DWORD i;
        char params[512] = "";
        size_t used = 0;
        for (i = 0; i < rec->NumberParameters && i < 4; i++)
        {
            int n = snprintf(params + used, sizeof(params) - used, " %p",
                             (void *)rec->ExceptionInformation[i]);
            if (n < 0 || (size_t)n >= sizeof(params) - used)
                break;
            used += (size_t)n;
        }
        fb_trace("!!!!! exception parameters:%s", params);
    }
}

static LONG WINAPI fb_unhandled_filter(EXCEPTION_POINTERS *ep)
{
    if (!g_in_handler)
    {
        g_in_handler = 1;
        fb_trace_exception("UNHANDLED EXCEPTION", ep);
        g_in_handler = 0;
    }
    return EXCEPTION_CONTINUE_SEARCH;   /* let Windows terminate the process */
}

static LONG WINAPI fb_vectored_handler(EXCEPTION_POINTERS *ep)
{
    DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;

    /* ignore the common non-fatal ones */
    if (code == EXCEPTION_BREAKPOINT || code == EXCEPTION_SINGLE_STEP ||
        code == 0xE06D7363 /* C++ exception */)
        return EXCEPTION_CONTINUE_SEARCH;

    if (!g_in_handler)
    {
        g_in_handler = 1;
        fb_trace_exception("first-chance exception", ep);
        g_in_handler = 0;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void fb_signal_handler(int sig)
{
    if (!g_in_handler)
    {
        g_in_handler = 1;
        fb_trace("!!!!! fatal signal %d (SIG%s) at thread %u", sig,
                 sig == SIGSEGV ? "SEGV" : sig == SIGABRT ? "ABRT" :
                 sig == SIGFPE ? "FPE" : sig == SIGILL ? "ILL" : "?",
                 (unsigned)GetCurrentThreadId());
        g_in_handler = 0;
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

void fb_trace_install_crash_handlers(void)
{
    static int installed;
    if (installed)
        return;
    if (!g_initialized)
        fb_trace_init(NULL);
    if (!g_enabled)
        return;
    installed = 1;

    SetUnhandledExceptionFilter(fb_unhandled_filter);
    AddVectoredExceptionHandler(1, fb_vectored_handler);
    signal(SIGSEGV, fb_signal_handler);
    signal(SIGABRT, fb_signal_handler);
    signal(SIGFPE, fb_signal_handler);
    signal(SIGILL, fb_signal_handler);
}

#else  /* !_WIN32 */

static void fb_signal_handler(int sig)
{
    if (!g_in_handler)
    {
        g_in_handler = 1;
        fb_trace("!!!!! fatal signal %d", sig);
        g_in_handler = 0;
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

void fb_trace_install_crash_handlers(void)
{
    if (!g_initialized)
        fb_trace_init(NULL);
    if (!g_enabled)
        return;
    signal(SIGSEGV, fb_signal_handler);
    signal(SIGABRT, fb_signal_handler);
    signal(SIGFPE, fb_signal_handler);
    signal(SIGILL, fb_signal_handler);
}

#endif
