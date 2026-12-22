/*
 * RomsetBOR - the file behind an open descriptor. A host file, because
 * <windows.h> cannot be included in the engines' sources.
 */
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <io.h>
#elif defined(__APPLE__)
#include <fcntl.h>
#include <sys/param.h>
#else
#include <unistd.h>
#endif

#include "fb_state_fdpath.h"

int fb_state_fd_path(int fd, char *out, size_t cap)
{
#if defined(_WIN32)
    char full[2048];
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    DWORD n;
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    n = GetFinalPathNameByHandleA(h, full, sizeof(full), 0);
    if (!n || n >= sizeof(full))
        return 0;
    /* "\\?\C:\..." and "\\?\UNC\server\..." back to the usual spellings */
    if (!strncmp(full, "\\\\?\\UNC\\", 8))
        return (size_t)snprintf(out, cap, "\\\\%s", full + 8) < cap;
    return (size_t)snprintf(out, cap, "%s",
                            strncmp(full, "\\\\?\\", 4) ? full : full + 4) < cap;
#elif defined(__APPLE__)
    char full[MAXPATHLEN];
    if (fcntl(fd, F_GETPATH, full) != 0)
        return 0;
    return (size_t)snprintf(out, cap, "%s", full) < cap;
#else
    char link[64];
    ssize_t n;
    snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    n = readlink(link, out, cap - 1);
    if (n <= 0 || (size_t)n >= cap - 1)
        return 0;
    out[n] = 0;
    return out[0] == '/';
#endif
}
