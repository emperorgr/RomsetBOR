/* Windows libretro DLL only.  RetroArch passes UTF-8 paths, but the C and
 * Win32 "A" functions read them in the ANSI code page, so non-English folder
 * names fail.  A DLL cannot choose its code page, so the linker redirects the
 * file functions used in the DLL (--wrap, see Makefile) to these versions,
 * which call the Unicode ones.  A string that is not valid UTF-8 is read as
 * ANSI, as before.  Not linked into the .exe programs: their manifest already
 * selects UTF-8. */
#ifdef _WIN32
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <wchar.h>

#define WPATH 4096

static int to_wide(const char *s, wchar_t *w, int cap)
{
    if (!s)
        return 0;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, cap))
        return 1;
    if (GetLastError() == ERROR_NO_UNICODE_TRANSLATION &&
        MultiByteToWideChar(CP_ACP, 0, s, -1, w, cap))
        return 1;
    errno = ENAMETOOLONG;
    SetLastError(ERROR_FILENAME_EXCED_RANGE);
    return 0;
}

static int to_utf8(const wchar_t *w, char *s, int cap)
{
    return WideCharToMultiByte(CP_UTF8, 0, w, -1, s, cap, NULL, NULL) > 0;
}

#define WIDE(name, src, fail) \
    wchar_t name[WPATH];      \
    if (!to_wide(src, name, WPATH)) return fail

FILE *__wrap_fopen(const char *path, const char *mode)
{
    wchar_t wm[32];
    WIDE(w, path, NULL);
    if (!to_wide(mode, wm, 32))
        return NULL;
    return _wfopen(w, wm);
}

int __wrap_open(const char *path, int flags, ...)
{
    int perm = 0;
    WIDE(w, path, -1);
    if (flags & _O_CREAT)
    {
        va_list ap;
        va_start(ap, flags);
        perm = va_arg(ap, int);
        va_end(ap);
    }
    return _wopen(w, flags, perm);
}

int __wrap_mkdir(const char *path)  { WIDE(w, path, -1); return _wmkdir(w); }
int __wrap_rmdir(const char *path)  { WIDE(w, path, -1); return _wrmdir(w); }
int __wrap_unlink(const char *path) { WIDE(w, path, -1); return _wunlink(w); }
int __wrap_remove(const char *path) { WIDE(w, path, -1); return _wremove(w); }

int __wrap_rename(const char *from, const char *to)
{
    WIDE(a, from, -1);
    WIDE(b, to, -1);
    return _wrename(a, b);
}

int __wrap__stat64(const char *path, struct _stat64 *st)
{
    WIDE(w, path, -1);
    return _wstat64(w, st);
}

int __wrap_stat(const char *path, struct stat *st)
{
    struct _stat64 s;
    WIDE(w, path, -1);
    if (_wstat64(w, &s) != 0)
        return -1;
    memset(st, 0, sizeof(*st));
    st->st_dev = s.st_dev;
    st->st_ino = s.st_ino;
    st->st_mode = s.st_mode;
    st->st_nlink = s.st_nlink;
    st->st_uid = s.st_uid;
    st->st_gid = s.st_gid;
    st->st_rdev = s.st_rdev;
    st->st_size = s.st_size;
    st->st_atime = s.st_atime;
    st->st_mtime = s.st_mtime;
    st->st_ctime = s.st_ctime;
    return 0;
}

/* UCRT toolchains (MSYS2 ucrt64) also use these two names. */
#define COPY_STAT(to, from)              \
    do                                   \
    {                                    \
        memset((to), 0, sizeof(*(to)));  \
        (to)->st_dev = (from).st_dev;    \
        (to)->st_ino = (from).st_ino;    \
        (to)->st_mode = (from).st_mode;  \
        (to)->st_nlink = (from).st_nlink;\
        (to)->st_uid = (from).st_uid;    \
        (to)->st_gid = (from).st_gid;    \
        (to)->st_rdev = (from).st_rdev;  \
        (to)->st_size = (from).st_size;  \
        (to)->st_atime = (from).st_atime;\
        (to)->st_mtime = (from).st_mtime;\
        (to)->st_ctime = (from).st_ctime;\
    } while (0)

int __wrap_stat64(const char *path, struct stat64 *st)
{
    struct _stat64 s;
    WIDE(w, path, -1);
    if (_wstat64(w, &s) != 0)
        return -1;
    COPY_STAT(st, s);
    return 0;
}

int __wrap_stat64i32(const char *path, struct _stat64i32 *st)
{
    struct _stat64 s;
    WIDE(w, path, -1);
    if (_wstat64(w, &s) != 0)
        return -1;
    if (s.st_size > 0x7fffffffLL)
    {
        errno = EOVERFLOW;
        return -1;
    }
    COPY_STAT(st, s);
    return 0;
}

/* Values are cached so the returned pointer stays valid, as with getenv. */
typedef struct env_entry
{
    struct env_entry *next;
    char *name, *value;
} env_entry;

static env_entry *env_cache;
static SRWLOCK env_lock = SRWLOCK_INIT;

char *__wrap_getenv(const char *name)
{
    wchar_t wn[256];
    const wchar_t *wv;
    char *value = NULL, *result = NULL;
    env_entry *e;
    int need;

    if (!to_wide(name, wn, 256) || !(wv = _wgetenv(wn)))
        return NULL;
    need = WideCharToMultiByte(CP_UTF8, 0, wv, -1, NULL, 0, NULL, NULL);
    if (need <= 0 || !(value = HeapAlloc(GetProcessHeap(), 0, (size_t)need)))
        return NULL;
    to_utf8(wv, value, need);
    AcquireSRWLockExclusive(&env_lock);
    for (e = env_cache; e && strcmp(e->name, name) != 0; e = e->next)
        ;
    if (e && strcmp(e->value, value) == 0)
    {
        HeapFree(GetProcessHeap(), 0, value);
        result = e->value;
    }
    else if (e)
    {
        e->value = value;      /* the old value may still be in use: kept */
        result = value;
    }
    else if ((e = HeapAlloc(GetProcessHeap(), 0, sizeof(*e) + strlen(name) + 1)) != NULL)
    {
        e->name = strcpy((char *)(e + 1), name);
        e->value = value;
        e->next = env_cache;
        env_cache = e;
        result = value;
    }
    else
    {
        HeapFree(GetProcessHeap(), 0, value);
    }
    ReleaseSRWLockExclusive(&env_lock);
    return result;
}

/* opendir/readdir/closedir with UTF-8 names.  The returned DIR pointer is this
 * structure; all three are wrapped together. */
typedef struct
{
    HANDLE h;
    WIN32_FIND_DATAW data;
    int first;
    struct dirent entry;
} u8_dir;

DIR *__wrap_opendir(const char *path)
{
    wchar_t w[WPATH + 3];
    size_t n;
    u8_dir *d;

    if (!path || !path[0])
    {
        errno = ENOENT;
        return NULL;
    }
    if (!to_wide(path, w, WPATH))
        return NULL;
    n = wcslen(w);
    if (w[n - 1] != L'/' && w[n - 1] != L'\\' && w[n - 1] != L':')
        w[n++] = L'\\';
    w[n++] = L'*';
    w[n] = 0;
    d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    d->h = FindFirstFileW(w, &d->data);
    if (d->h == INVALID_HANDLE_VALUE)
    {
        errno = GetLastError() == ERROR_DIRECTORY ? ENOTDIR : ENOENT;
        free(d);
        return NULL;
    }
    d->first = 1;
    return (DIR *)d;
}

struct dirent *__wrap_readdir(DIR *dir)
{
    u8_dir *d = (u8_dir *)dir;
    if (!d)
        return NULL;
    for (;;)
    {
        if (!d->first && !FindNextFileW(d->h, &d->data))
            return NULL;
        d->first = 0;
        /* a name too long for dirent is left out */
        if (to_utf8(d->data.cFileName, d->entry.d_name, (int)sizeof(d->entry.d_name)))
        {
            d->entry.d_namlen = (unsigned short)strlen(d->entry.d_name);
            return &d->entry;
        }
    }
}

int __wrap_closedir(DIR *dir)
{
    u8_dir *d = (u8_dir *)dir;
    if (!d)
        return -1;
    FindClose(d->h);
    free(d);
    return 0;
}

static char *__cdecl u_fullpath(char *out, const char *path, size_t size)
{
    wchar_t full[WPATH];
    char utf[WPATH * 3];
    size_t n;
    WIDE(w, path && path[0] ? path : ".", NULL);
    if (!_wfullpath(full, w, WPATH) || !to_utf8(full, utf, (int)sizeof(utf)))
        return NULL;
    n = strlen(utf);
    if (!out)
    {
        /* the caller frees it, so it comes from the same (wrapped) malloc */
        out = malloc(n + 1);
        if (!out)
            return NULL;
    }
    else if (n >= size)
    {
        errno = ERANGE;
        return NULL;
    }
    memcpy(out, utf, n + 1);
    return out;
}

/* Functions imported from DLLs are called through __imp_ pointers. */
static int   __cdecl u_mkdir(const char *p)  { return __wrap_mkdir(p); }
static int   __cdecl u_rmdir(const char *p)  { return __wrap_rmdir(p); }
static int   __cdecl u_unlink(const char *p) { return __wrap_unlink(p); }
static int   __cdecl u_stat64(const char *p, struct _stat64 *s) { return __wrap__stat64(p, s); }

static BOOL WINAPI u_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES sa)
{
    WIDE(w, p, FALSE);
    return CreateDirectoryW(w, sa);
}

static BOOL WINAPI u_GetFileAttributesExA(LPCSTR p, GET_FILEEX_INFO_LEVELS level, LPVOID out)
{
    WIDE(w, p, FALSE);
    /* WIN32_FILE_ATTRIBUTE_DATA has no strings: same layout for A and W */
    return GetFileAttributesExW(w, level, out);
}

static BOOL WINAPI u_MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags)
{
    wchar_t b[WPATH];
    WIDE(a, from, FALSE);
    if (to && !to_wide(to, b, WPATH))
        return FALSE;
    return MoveFileExW(a, to ? b : NULL, flags);
}

/* Converts w into buf; returns the length, or size when it does not fit. */
static DWORD out_utf8(const wchar_t *w, char *buf, DWORD size)
{
    char full[WPATH * 3];
    size_t n;
    if (!to_utf8(w, full, (int)sizeof(full)))
        return 0;
    n = strlen(full);
    if (n >= size)
    {
        if (size)
        {
            memcpy(buf, full, size - 1);
            buf[size - 1] = 0;
        }
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return size;
    }
    memcpy(buf, full, n + 1);
    return (DWORD)n;
}

static DWORD WINAPI u_GetModuleFileNameA(HMODULE mod, LPSTR buf, DWORD size)
{
    wchar_t w[WPATH];
    DWORD n = GetModuleFileNameW(mod, w, WPATH);
    if (!n || n >= WPATH)
        return 0;
    return out_utf8(w, buf, size);
}

static DWORD WINAPI u_GetFinalPathNameByHandleA(HANDLE h, LPSTR buf, DWORD size, DWORD flags)
{
    wchar_t w[WPATH];
    DWORD n = GetFinalPathNameByHandleW(h, w, WPATH, flags);
    if (!n || n >= WPATH)
        return 0;
    return out_utf8(w, buf, size);
}

void *__wrap___imp__mkdir  = (void *)u_mkdir;
void *__wrap___imp__rmdir  = (void *)u_rmdir;
void *__wrap___imp__unlink = (void *)u_unlink;
void *__wrap___imp__fullpath = (void *)u_fullpath;
void *__wrap___imp__stat64 = (void *)u_stat64;
void *__wrap___imp_CreateDirectoryA = (void *)u_CreateDirectoryA;
void *__wrap___imp_GetFileAttributesExA = (void *)u_GetFileAttributesExA;
void *__wrap___imp_MoveFileExA = (void *)u_MoveFileExA;
void *__wrap___imp_GetModuleFileNameA = (void *)u_GetModuleFileNameA;
void *__wrap___imp_GetFinalPathNameByHandleA = (void *)u_GetFinalPathNameByHandleA;
#endif
