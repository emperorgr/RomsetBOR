/*
 * RomsetBOR - embedded LICENSES.txt text and first-run save-directory copy.
 *
 * The notice text lives in LICENSES.txt at the repository root and is embedded
 * through the generated fb_licenses_text.h header.  The save-directory copy is
 * only rewritten when it is missing or differs (outdated); the game folder is
 * never used.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#include "fb_licenses.h"
#include "fb_licenses_text.h"

const char *fb_licenses_text(void)
{
    return fb_licenses_text_data;
}

static int fb_lic_mkdir_p(const char *dir)
{
    char tmp[1200];
    size_t n, i;
    if (!dir || !dir[0] || strlen(dir) >= sizeof(tmp))
        return 0;
    snprintf(tmp, sizeof(tmp), "%s", dir);
    n = strlen(tmp);
    for (i = 1; i < n; i++)
    {
        if (tmp[i] == '/' || tmp[i] == '\\')
        {
            char c = tmp[i];
            tmp[i] = 0;
            if (tmp[0] && !(strlen(tmp) == 2 && tmp[1] == ':'))
#ifdef _WIN32
                _mkdir(tmp);
#else
                mkdir(tmp, 0777);
#endif
            tmp[i] = c;
        }
    }
#ifdef _WIN32
    _mkdir(tmp);
#else
    mkdir(tmp, 0777);
#endif
    return 1;
}

static int fb_lic_read_file(const char *path, char **out, size_t *len_out)
{
    FILE *f;
    long sz;
    char *buf;
    size_t got;
    *out = NULL;
    *len_out = 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0)
    {
        fclose(f);
        return 0;
    }
    buf = (char *)malloc((size_t)sz + 1);
    if (!buf)
    {
        fclose(f);
        return 0;
    }
    got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;
    *out = buf;
    *len_out = got;
    return 1;
}

int fb_licenses_ensure_file(const char *save_dir)
{
    const char *text = fb_licenses_text();
    size_t text_len = strlen(text);
    char path[1400], tmp[1440];
    char *old = NULL;
    size_t old_len = 0;
    FILE *f;
    int same = 0;
    char sep;

    if (!save_dir || !save_dir[0])
        return 0;
    fb_lic_mkdir_p(save_dir);
    sep = (strchr(save_dir, '\\') && !strchr(save_dir, '/')) ? '\\' : '/';
    if (snprintf(path, sizeof(path), "%s%cLICENSES.txt", save_dir, sep) >=
        (int)sizeof(path))
        return 0;
    if (fb_lic_read_file(path, &old, &old_len))
    {
        same = old_len == text_len && memcmp(old, text, text_len) == 0;
        free(old);
        if (same)
            return 1;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp))
        return 0;
    f = fopen(tmp, "wb");
    if (!f)
        return 0;
    if (fwrite(text, 1, text_len, f) != text_len || fflush(f) != 0)
    {
        fclose(f);
        remove(tmp);
        return 0;
    }
    fclose(f);
    remove(path);
    if (rename(tmp, path) != 0)
    {
        remove(tmp);
        f = fopen(path, "wb");
        if (!f)
            return 0;
        if (fwrite(text, 1, text_len, f) != text_len || fclose(f) != 0)
        {
            remove(path);
            return 0;
        }
    }
    return 1;
}
