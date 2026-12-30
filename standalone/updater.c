/*
 * romsetbor-updater.exe: tiny hidden helper for RomsetBOR self-update.
 *
 * Waits for the engine process to exit, backs up the current engine files
 * under backups\updates\<timestamp>\ and swaps the staged files into place
 * (or restores a backup for rollback). It never kills a running process and
 * never touches Saves, captures, games/paks or the engine's config.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>

#ifdef _WIN32

#include <windows.h>

#define UP_MAX_PATH 2048

static FILE *g_log;

static void log_open(const char *path)
{
    if (!path || !*path)
        return;
    g_log = fopen(path, "a");
}

static void up_log(const char *fmt, ...)
{
    char line[2048];
    va_list ap;
    SYSTEMTIME st;

    if (!g_log)
        return;
    GetLocalTime(&st);
    snprintf(line, sizeof(line), "[%04u-%02u-%02u %02u:%02u:%02u] ",
             (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
             (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond);
    va_start(ap, fmt);
    vsnprintf(line + strlen(line), sizeof(line) - strlen(line), fmt, ap);
    va_end(ap);
    fputs(line, g_log);
    fputc('\n', g_log);
    fflush(g_log);
}

static int mkdir_one(const char *path)
{
    if (CreateDirectoryA(path, NULL))
        return 1;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

static int mkdir_p(const char *path)
{
    char tmp[UP_MAX_PATH];
    size_t len, i;

    if (!path || !*path)
        return 0;
    len = strlen(path);
    if (len >= sizeof(tmp))
        return 0;
    memcpy(tmp, path, len + 1);
    for (i = 1; i < len; i++)
    {
        if ((tmp[i] == '\\' || tmp[i] == '/') &&
            !(i == 2 && tmp[1] == ':'))
        {
            char save = tmp[i];
            tmp[i] = 0;
            if (!mkdir_one(tmp))
                return 0;
            tmp[i] = save;
        }
    }
    if (len > 1 && (tmp[len - 1] == '\\' || tmp[len - 1] == '/'))
    {
        tmp[len - 1] = 0;
        if (!tmp[0])
            return 1;
    }
    return mkdir_one(tmp);
}

static int ensure_parent(const char *path)
{
    char parent[UP_MAX_PATH];
    char *bs, *fs, *slash;
    if (strlen(path) >= sizeof(parent))
        return 0;
    strcpy(parent, path);
    bs = strrchr(parent, '\\');
    fs = strrchr(parent, '/');
    slash = (fs && (!bs || fs > bs)) ? fs : bs;
    if (!slash)
        return 1;
    *slash = 0;
    if (!parent[0])
        return 1;
    return mkdir_p(parent);
}

static int path_exists(const char *path)
{
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

static int path_is_dir(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void remove_tree(const char *path)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char pattern[UP_MAX_PATH];
    char child[UP_MAX_PATH];

    if (!path || !*path)
        return;
    if (!path_is_dir(path))
    {
        DeleteFileA(path);
        return;
    }
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
    h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
                continue;
            snprintf(child, sizeof(child), "%s\\%s", path, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                remove_tree(child);
            else
            {
                SetFileAttributesA(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(child);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(path);
}

static int ci_equal(const char *a, const char *b)
{
    return a && b && _stricmp(a, b) == 0;
}

static int ci_starts(const char *s, const char *prefix)
{
    size_t n = strlen(prefix);
    if (strlen(s) < n)
        return 0;
    return _strnicmp(s, prefix, n) == 0;
}

static int ci_ends(const char *s, const char *suffix)
{
    size_t ls = strlen(s), lf = strlen(suffix);
    if (lf > ls)
        return 0;
    return _stricmp(s + ls - lf, suffix) == 0;
}

static void get_own_exe(char *out, size_t size)
{
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)size);
    if (n == 0 || n >= size)
        out[0] = 0;
}

static int same_path(const char *a, const char *b)
{
    char fa[UP_MAX_PATH], fb[UP_MAX_PATH];
    if (!a || !b)
        return 0;
    if (!_fullpath(fa, a, sizeof(fa)) || !_fullpath(fb, b, sizeof(fb)))
        return _stricmp(a, b) == 0;
    return _stricmp(fa, fb) == 0;
}

static int retry_win_error(DWORD e)
{
    return e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION ||
           e == ERROR_LOCK_VIOLATION;
}

static int move_file_retry(const char *src, const char *dst, DWORD flags)
{
    int attempt;
    for (attempt = 0; attempt < 30; attempt++)
    {
        if (MoveFileExA(src, dst, flags))
            return 1;
        {
            DWORD e = GetLastError();
            if (!retry_win_error(e))
                break;
            if (attempt == 5 && path_exists(dst))
            {
                DWORD a = GetFileAttributesA(dst);
                if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
                    SetFileAttributesA(dst, a & ~FILE_ATTRIBUTE_READONLY);
            }
            Sleep(100);
        }
    }
    return 0;
}

static int copy_file(const char *src, const char *dst, char *err, size_t errsize)
{
    int attempt;
    if (!ensure_parent(dst))
    {
        snprintf(err, errsize, "could not create folder for %s", dst);
        return 0;
    }
    for (attempt = 0; attempt < 30; attempt++)
    {
        if (CopyFileA(src, dst, FALSE))
            return 1;
        {
            DWORD e = GetLastError();
            if (!retry_win_error(e))
            {
                snprintf(err, errsize, "CopyFile failed for %s (%lu)", dst, (unsigned long)e);
                return 0;
            }
            if (attempt == 5 && path_exists(dst))
            {
                DWORD a = GetFileAttributesA(dst);
                if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
                    SetFileAttributesA(dst, a & ~FILE_ATTRIBUTE_READONLY);
            }
            Sleep(100);
        }
    }
    snprintf(err, errsize, "CopyFile failed for %s (still locked)", dst);
    return 0;
}

static int move_replace(const char *src, const char *dst, const char *own_exe,
                        char *err, size_t errsize)
{
    if (!ensure_parent(dst))
    {
        snprintf(err, errsize, "could not create folder for %s", dst);
        return 0;
    }
    if (own_exe && *own_exe && same_path(dst, own_exe))
    {
        char oldpath[UP_MAX_PATH];
        snprintf(oldpath, sizeof(oldpath), "%s.old", dst);
        DeleteFileA(oldpath);
        if (!move_file_retry(own_exe, oldpath, MOVEFILE_REPLACE_EXISTING))
        {
            snprintf(err, errsize, "could not move running updater aside (%lu)",
                     (unsigned long)GetLastError());
            return 0;
        }
        if (!move_file_retry(src, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            snprintf(err, errsize, "could not replace updater (%lu)",
                     (unsigned long)GetLastError());
            return 0;
        }
        return 1;
    }
    if (!move_file_retry(src, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        snprintf(err, errsize, "could not move %s into place (%lu)", dst,
                 (unsigned long)GetLastError());
        return 0;
    }
    return 1;
}

static int copy_replace(const char *src, const char *dst, const char *own_exe,
                        char *err, size_t errsize)
{
    char tmp[UP_MAX_PATH];
    if (!ensure_parent(dst))
    {
        snprintf(err, errsize, "could not create folder for %s", dst);
        return 0;
    }
    snprintf(tmp, sizeof(tmp), "%s.new", dst);
    DeleteFileA(tmp);
    if (!copy_file(src, tmp, err, errsize))
        return 0;
    if (own_exe && *own_exe && same_path(dst, own_exe))
    {
        char oldpath[UP_MAX_PATH];
        snprintf(oldpath, sizeof(oldpath), "%s.old", dst);
        DeleteFileA(oldpath);
        if (!move_file_retry(own_exe, oldpath, MOVEFILE_REPLACE_EXISTING))
        {
            DeleteFileA(tmp);
            snprintf(err, errsize, "could not move running updater aside (%lu)",
                     (unsigned long)GetLastError());
            return 0;
        }
        if (!move_file_retry(tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileA(tmp);
            snprintf(err, errsize, "could not replace updater (%lu)",
                     (unsigned long)GetLastError());
            return 0;
        }
        return 1;
    }
    if (!move_file_retry(tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileA(tmp);
        snprintf(err, errsize, "could not replace %s (%lu)", dst, (unsigned long)GetLastError());
        return 0;
    }
    return 1;
}

typedef struct
{
    char **items;
    int count;
    int cap;
} PathList;

static void list_free(PathList *l)
{
    int i;
    if (!l)
        return;
    for (i = 0; i < l->count; i++)
        free(l->items[i]);
    free(l->items);
    l->items = NULL;
    l->count = l->cap = 0;
}

static int list_add(PathList *l, const char *s)
{
    char *copy;
    if (l->count >= l->cap)
    {
        int ncap = l->cap ? l->cap * 2 : 64;
        char **ni = (char **)realloc(l->items, (size_t)ncap * sizeof(char *));
        if (!ni)
            return 0;
        l->items = ni;
        l->cap = ncap;
    }
    copy = (char *)malloc(strlen(s) + 1);
    if (!copy)
        return 0;
    strcpy(copy, s);
    l->items[l->count++] = copy;
    return 1;
}

static int safe_rel(const char *raw)
{
    size_t len = strlen(raw), i = 0;
    if (!len || raw[0] == '/' || raw[0] == '\\')
        return 0;
    if (strchr(raw, ':'))
        return 0;
    while (i < len)
    {
        size_t start = i;
        while (i < len && raw[i] != '/' && raw[i] != '\\')
            i++;
        if (i == start)
            return 0;
        if ((i - start == 1 && raw[start] == '.') ||
            (i - start == 2 && raw[start] == '.' && raw[start + 1] == '.'))
            return 0;
        if (i < len)
            i++;
    }
    return 1;
}

static int read_manifest(const char *path, PathList *out, char *err, size_t errsize)
{
    FILE *f = fopen(path, "rb");
    char line[UP_MAX_PATH];
    if (!f)
    {
        snprintf(err, errsize, "could not open update manifest %s", path);
        return 0;
    }
    while (fgets(line, sizeof(line), f))
    {
        size_t n = strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r' ||
                         line[n - 1] == ' ' || line[n - 1] == '\t'))
            line[--n] = 0;
        if (!n)
            continue;
        if (!safe_rel(line))
        {
            fclose(f);
            snprintf(err, errsize, "unsafe path in update manifest: %s", line);
            return 0;
        }
        if (!list_add(out, line))
        {
            fclose(f);
            snprintf(err, errsize, "out of memory");
            return 0;
        }
    }
    fclose(f);
    if (out->count == 0)
    {
        snprintf(err, errsize, "update manifest is empty");
        return 0;
    }
    return 1;
}

static int make_unique_backup_dir(const char *backup_root, char *out, size_t size)
{
    SYSTEMTIME st;
    int n = 1;
    char base[128];
    char full[UP_MAX_PATH];

    GetLocalTime(&st);
    snprintf(base, sizeof(base), "%04u%02u%02u-%02u%02u%02u",
             (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
             (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond);
    for (;;)
    {
        if (n == 1)
            snprintf(out, size, "%s\\%s", backup_root, base);
        else
            snprintf(out, size, "%s\\%s-%d", backup_root, base, n);
        if (!path_exists(out))
        {
            if (!mkdir_p(out))
                return 0;
            return 1;
        }
        n++;
    }
}

static int backup_file(const char *target, const char *backup_root, const char *rel,
                       char *err, size_t errsize)
{
    char src[UP_MAX_PATH], dst[UP_MAX_PATH], rel_win[UP_MAX_PATH];
    size_t k;
    if (strlen(rel) >= sizeof(rel_win))
    {
        snprintf(err, errsize, "path too long for backup: %s", rel);
        return 0;
    }
    strcpy(rel_win, rel);
    for (k = 0; rel_win[k]; k++)
        if (rel_win[k] == '/')
            rel_win[k] = '\\';
    if (strlen(target) + 1 + strlen(rel_win) >= sizeof(src) ||
        strlen(backup_root) + 1 + strlen(rel_win) >= sizeof(dst))
    {
        snprintf(err, errsize, "path too long for backup: %s", rel);
        return 0;
    }
    snprintf(src, sizeof(src), "%s\\%s", target, rel_win);
    snprintf(dst, sizeof(dst), "%s\\%s", backup_root, rel_win);
    if (!path_exists(src))
        return 1;
    if (path_exists(dst))
        return 1;
    return copy_file(src, dst, err, errsize);
}

static int backup_engine_pattern_files(const char *target, const char *backup_root,
                                       char *err, size_t errsize)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char pattern[UP_MAX_PATH];

    snprintf(pattern, sizeof(pattern), "%s\\*", target);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 1;
    do
    {
        const char *name = fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        if (!ci_starts(name, "romsetbor"))
            continue;
        if (!ci_ends(name, ".exe") && !ci_ends(name, ".dll") && !ci_ends(name, ".info"))
            continue;
        if (!backup_file(target, backup_root, name, err, errsize))
        {
            FindClose(h);
            return 0;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 1;
}

static void write_backup_info(const char *backup_dir, const char *version,
                              const PathList *created, int version_existed)
{
    char path[UP_MAX_PATH];
    FILE *f;
    SYSTEMTIME st;
    int i;
    snprintf(path, sizeof(path), "%s\\backup_info.txt", backup_dir);
    f = fopen(path, "wb");
    if (!f)
        return;
    GetLocalTime(&st);
    fprintf(f, "RomsetBOR self-update backup\r\n");
    fprintf(f, "time=%04u-%02u-%02u %02u:%02u:%02u\r\n",
            (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
            (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond);
    if (version && *version)
        fprintf(f, "version=%s\r\n", version);
    fprintf(f, "version_existed=%d\r\n", version_existed ? 1 : 0);
    if (created)
        for (i = 0; i < created->count; i++)
            fprintf(f, "created=%s\r\n", created->items[i]);
    fclose(f);
}

static void cleanup_created_from_info(const char *backup_dir, const char *target)
{
    char path[UP_MAX_PATH];
    FILE *f;
    char line[UP_MAX_PATH];
    int version_existed = 1;
    PathList to_delete;

    memset(&to_delete, 0, sizeof(to_delete));
    snprintf(path, sizeof(path), "%s\\backup_info.txt", backup_dir);
    f = fopen(path, "rb");
    if (!f)
        return;
    while (fgets(line, sizeof(line), f))
    {
        size_t n = strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            line[--n] = 0;
        if (!strncmp(line, "version_existed=", 16))
            version_existed = atoi(line + 16) != 0;
        else if (!strncmp(line, "created=", 8) && line[8])
            list_add(&to_delete, line + 8);
    }
    fclose(f);
    {
        int i;
        for (i = 0; i < to_delete.count; i++)
        {
            char dst[UP_MAX_PATH];
            char rel_win[UP_MAX_PATH];
            size_t k;
            if (strlen(to_delete.items[i]) >= sizeof(rel_win) ||
                strlen(target) + 1 + strlen(to_delete.items[i]) >= sizeof(dst))
                continue;
            strcpy(rel_win, to_delete.items[i]);
            for (k = 0; rel_win[k]; k++)
                if (rel_win[k] == '/')
                    rel_win[k] = '\\';
            snprintf(dst, sizeof(dst), "%s\\%s", target, rel_win);
            SetFileAttributesA(dst, FILE_ATTRIBUTE_NORMAL);
            if (DeleteFileA(dst))
                up_log("rollback: removed newly added %s", to_delete.items[i]);
        }
    }
    if (!version_existed)
    {
        char vpath[UP_MAX_PATH];
        snprintf(vpath, sizeof(vpath), "%s\\version.txt", target);
        DeleteFileA(vpath);
    }
    list_free(&to_delete);
}

static int wait_for_pid(unsigned long pid)
{
    HANDLE h;
    DWORD w;
    if (!pid)
        return 1;
    h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);
    if (!h)
    {
        if (GetLastError() == ERROR_INVALID_PARAMETER)
            return 1; /* already gone */
        up_log("wait: OpenProcess(%lu) failed (%lu)", pid, (unsigned long)GetLastError());
        return 0;
    }
    up_log("wait: waiting for engine pid %lu to exit", pid);
    w = WaitForSingleObject(h, INFINITE);
    CloseHandle(h);
    if (w != WAIT_OBJECT_0)
    {
        up_log("wait: WaitForSingleObject failed (%lu)", (unsigned long)w);
        return 0;
    }
    up_log("wait: engine pid %lu exited", pid);
    return 1;
}

static void relaunch(const char *exe, char **args, int arg_count, const char *cwd)
{
    char cmdline[32768];
    size_t pos = 0;
    int i;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    if (!exe || !*exe)
        return;
    cmdline[0] = 0;
#define APPEND_PART(text) do { \
        size_t _n = strlen(text); \
        if (pos + _n + 1 < sizeof(cmdline)) { memcpy(cmdline + pos, text, _n); pos += _n; cmdline[pos] = 0; } \
    } while (0)
    {
        char quoted[UP_MAX_PATH + 4];
        snprintf(quoted, sizeof(quoted), "\"%s\"", exe);
        APPEND_PART(quoted);
    }
    for (i = 0; i < arg_count; i++)
    {
        const char *arg = args[i];
        int need = !*arg;
        const char *q;
        size_t slashes = 0;
        for (q = arg; *q; q++)
            if (*q == ' ' || *q == '\t' || *q == '"')
                need = 1;
        APPEND_PART(" ");
        if (!need)
        {
            APPEND_PART(arg);
            continue;
        }
        APPEND_PART("\"");
        for (q = arg; *q; q++)
        {
            if (*q == '\\')
                slashes++;
            else if (*q == '"')
            {
                size_t k;
                for (k = 0; k < slashes * 2 + 1; k++)
                    APPEND_PART("\\");
                APPEND_PART("\"");
                slashes = 0;
            }
            else
            {
                size_t k;
                for (k = 0; k < slashes; k++)
                    APPEND_PART("\\");
                slashes = 0;
                {
                    char one[2];
                    one[0] = *q;
                    one[1] = 0;
                    APPEND_PART(one);
                }
            }
        }
        {
            size_t k;
            for (k = 0; k < slashes * 2; k++)
                APPEND_PART("\\");
        }
        APPEND_PART("\"");
    }
#undef APPEND_PART
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessA(exe, cmdline, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi))
    {
        up_log("relaunch: started %s", exe);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    else
    {
        up_log("relaunch: failed to start %s (%lu)", exe, (unsigned long)GetLastError());
    }
}

static int restore_tree(const char *backup_dir, const char *rel_prefix,
                        const char *target, const char *own_exe)
{
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char pattern[UP_MAX_PATH];
    char err[512];

    if (rel_prefix && *rel_prefix)
        snprintf(pattern, sizeof(pattern), "%s\\%s*", backup_dir, rel_prefix);
    else
        snprintf(pattern, sizeof(pattern), "%s\\*", backup_dir);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 1;
    do
    {
        const char *name = fd.cFileName;
        char rel[UP_MAX_PATH], src[UP_MAX_PATH], dst[UP_MAX_PATH];
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        if ((!rel_prefix || !*rel_prefix) &&
            (!strcmp(name, "backup_info.txt") || !strcmp(name, "backup.json") ||
             !strcmp(name, "update_manifest.txt")))
            continue;
        snprintf(rel, sizeof(rel), "%s%s", rel_prefix ? rel_prefix : "", name);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            char child[UP_MAX_PATH];
            snprintf(child, sizeof(child), "%s%s\\", rel_prefix ? rel_prefix : "", name);
            if (!restore_tree(backup_dir, child, target, own_exe))
            {
                FindClose(h);
                return 0;
            }
            continue;
        }
        snprintf(src, sizeof(src), "%s\\%s", backup_dir, rel);
        snprintf(dst, sizeof(dst), "%s\\%s", target, rel);
        if (!safe_rel(rel))
            continue;
        if (!copy_replace(src, dst, own_exe, err, sizeof(err)))
        {
            up_log("rollback: %s", err);
            FindClose(h);
            return 0;
        }
        up_log("rollback: restored %s", rel);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 1;
}

int main(int argc, char **argv)
{
    const char *stage = NULL;
    const char *target = NULL;
    const char *backup_root = NULL;
    const char *rollback = NULL;
    const char *log_path = NULL;
    const char *version = NULL;
    const char *restart_exe = NULL;
    char *restart_args[512];
    int restart_argc = 0;
    unsigned long wait_pid = 0;
    int i;
    char own_exe[UP_MAX_PATH];
    char err[512];
    int rc = 1;
    PathList manifest;
    char backup_dir[UP_MAX_PATH] = "";
    char backup_parent[UP_MAX_PATH];
    int have_backup_parent = 0;

    memset(&manifest, 0, sizeof(manifest));
    for (i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--wait-pid") && i + 1 < argc)
            wait_pid = strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--stage") && i + 1 < argc)
            stage = argv[++i];
        else if (!strcmp(argv[i], "--target") && i + 1 < argc)
            target = argv[++i];
        else if (!strcmp(argv[i], "--backup-root") && i + 1 < argc)
            backup_root = argv[++i];
        else if (!strcmp(argv[i], "--rollback") && i + 1 < argc)
            rollback = argv[++i];
        else if (!strcmp(argv[i], "--log") && i + 1 < argc)
            log_path = argv[++i];
        else if (!strcmp(argv[i], "--version") && i + 1 < argc)
            version = argv[++i];
        else if (!strcmp(argv[i], "--restart-exe") && i + 1 < argc)
            restart_exe = argv[++i];
        else if (!strcmp(argv[i], "--restart-arg") && i + 1 < argc)
        {
            if (restart_argc < (int)(sizeof(restart_args) / sizeof(restart_args[0])))
                restart_args[restart_argc++] = argv[++i];
            else
                ++i;
        }
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h"))
        {
            printf("romsetbor-updater.exe --wait-pid <pid> --target <dir> "
                   "--stage <dir> --backup-root <dir> [--log <file>] "
                   "[--version <text>] [--restart-exe <exe> --restart-arg <arg>...]\n"
                   "romsetbor-updater.exe --wait-pid <pid> --target <dir> "
                   "--rollback <backup-dir> [--log <file>] [--restart-exe <exe> ...]\n");
            return 0;
        }
    }
    get_own_exe(own_exe, sizeof(own_exe));
    if (own_exe[0])
    {
        char oldpath[UP_MAX_PATH];
        snprintf(oldpath, sizeof(oldpath), "%s.old", own_exe);
        DeleteFileA(oldpath);
    }
    if (!target || !*target)
    {
        fprintf(stderr, "romsetbor-updater: --target is required\n");
        return 1;
    }
    if (!rollback && !stage)
    {
        fprintf(stderr, "romsetbor-updater: --stage or --rollback is required\n");
        return 1;
    }
    if (!rollback && (!backup_root || !*backup_root))
    {
        snprintf(backup_parent, sizeof(backup_parent), "%s\\backups\\updates", target);
        backup_root = backup_parent;
    }
    if (log_path && *log_path)
    {
        if (rollback)
        {
            if (ensure_parent(log_path))
                log_open(log_path);
        }
        else
        {
            if (mkdir_p(backup_root))
                log_open(log_path);
        }
    }
    up_log("updater start: mode=%s target=%s pid=%lu", rollback ? "rollback" : "swap",
           target, wait_pid);
    if (!wait_for_pid(wait_pid))
        goto done;

    if (rollback)
    {
        if (!path_is_dir(rollback))
        {
            up_log("rollback: backup folder not found: %s", rollback);
            goto done;
        }
        if (!restore_tree(rollback, "", target, own_exe))
            goto done;
        cleanup_created_from_info(rollback, target);
        up_log("rollback complete from %s", rollback);
        rc = 0;
    }
    else
    {
        char manifest_path[UP_MAX_PATH];
        PathList created;
        int version_existed;
        int fi;
        int moved = 0;
        memset(&created, 0, sizeof(created));
        if (!path_is_dir(stage))
        {
            up_log("swap: stage folder not found: %s", stage);
            goto done;
        }
        snprintf(manifest_path, sizeof(manifest_path), "%s\\update_manifest.txt", stage);
        if (!read_manifest(manifest_path, &manifest, err, sizeof(err)))
        {
            up_log("swap: %s", err);
            goto done;
        }
        if (!mkdir_p(backup_root) ||
            !make_unique_backup_dir(backup_root, backup_dir, sizeof(backup_dir)))
        {
            up_log("swap: could not create backup folder under %s", backup_root);
            goto done;
        }
        up_log("swap: backup folder %s", backup_dir);
        for (fi = 0; fi < manifest.count; fi++)
        {
            char full[UP_MAX_PATH];
            const char *rel = manifest.items[fi];
            if (strlen(target) + 1 + strlen(rel) < sizeof(full))
            {
                char rel_win[UP_MAX_PATH];
                size_t k;
                strncpy(rel_win, rel, sizeof(rel_win) - 1);
                rel_win[sizeof(rel_win) - 1] = 0;
                for (k = 0; rel_win[k]; k++)
                    if (rel_win[k] == '/')
                        rel_win[k] = '\\';
                snprintf(full, sizeof(full), "%s\\%s", target, rel_win);
                if (!path_exists(full))
                {
                    if (!list_add(&created, rel))
                    {
                        up_log("swap: out of memory");
                        list_free(&created);
                        goto done;
                    }
                }
            }
            if (!backup_file(target, backup_dir, manifest.items[fi], err, sizeof(err)))
            {
                up_log("swap: backup failed: %s", err);
                list_free(&created);
                goto done;
            }
        }
        if (!backup_engine_pattern_files(target, backup_dir, err, sizeof(err)))
        {
            up_log("swap: backup failed: %s", err);
            list_free(&created);
            goto done;
        }
        if (!backup_file(target, backup_dir, "version.txt", err, sizeof(err)))
        {
            up_log("swap: version backup failed: %s", err);
            list_free(&created);
            goto done;
        }
        {
            char vpath[UP_MAX_PATH];
            snprintf(vpath, sizeof(vpath), "%s\\version.txt", target);
            version_existed = path_exists(vpath);
        }
        write_backup_info(backup_dir, version, &created, version_existed);
        list_free(&created);

        for (fi = 0; fi < manifest.count; fi++)
        {
            char rel_win[UP_MAX_PATH];
            char src[UP_MAX_PATH], dst[UP_MAX_PATH];
            size_t k;
            const char *rel = manifest.items[fi];
            if (strlen(stage) + 1 + strlen(rel) >= sizeof(src) ||
                strlen(target) + 1 + strlen(rel) >= sizeof(dst))
            {
                up_log("swap: path too long: %s", rel);
                break;
            }
            strcpy(rel_win, rel);
            for (k = 0; rel_win[k]; k++)
                if (rel_win[k] == '/')
                    rel_win[k] = '\\';
            snprintf(src, sizeof(src), "%s\\%s", stage, rel_win);
            snprintf(dst, sizeof(dst), "%s\\%s", target, rel_win);
            if (!path_exists(src))
            {
                up_log("swap: staged file missing: %s", rel);
                break;
            }
            if (!move_replace(src, dst, own_exe, err, sizeof(err)))
            {
                up_log("swap: %s", err);
                break;
            }
            up_log("swap: installed %s", rel);
            moved++;
        }
        if (fi != manifest.count)
        {
            int ri;
            for (ri = 0; ri < moved; ri++)
            {
                char rel_win[UP_MAX_PATH];
                char src[UP_MAX_PATH], dst[UP_MAX_PATH];
                size_t k;
                const char *rel = manifest.items[ri];
                if (strlen(backup_dir) + 1 + strlen(rel) >= sizeof(src) ||
                    strlen(target) + 1 + strlen(rel) >= sizeof(dst))
                    continue;
                strcpy(rel_win, rel);
                for (k = 0; rel_win[k]; k++)
                    if (rel_win[k] == '/')
                        rel_win[k] = '\\';
                snprintf(src, sizeof(src), "%s\\%s", backup_dir, rel_win);
                snprintf(dst, sizeof(dst), "%s\\%s", target, rel_win);
                if (path_exists(src) &&
                    !copy_replace(src, dst, own_exe, err, sizeof(err)))
                    up_log("swap: rollback of %s failed: %s", rel, err);
            }
            cleanup_created_from_info(backup_dir, target);
            up_log("swap: failed; restored previous files where possible");
            goto done;
        }
        if (version && *version)
        {
            char vpath[UP_MAX_PATH];
            FILE *vf;
            snprintf(vpath, sizeof(vpath), "%s\\version.txt", target);
            vf = fopen(vpath, "wb");
            if (vf)
            {
                fprintf(vf, "RomsetBOR %s\r\n", version);
                fclose(vf);
            }
        }
        remove_tree(stage);
        up_log("swap complete: backup=%s", backup_dir);
        rc = 0;
    }

    if (rc == 0 && restart_exe && *restart_exe)
        relaunch(restart_exe, restart_args, restart_argc, target);

done:
    list_free(&manifest);
    if (g_log)
        fclose(g_log);
    return rc;
}

#else

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    fprintf(stderr, "romsetbor-updater is only implemented on Windows\n");
    return 1;
}

#endif
