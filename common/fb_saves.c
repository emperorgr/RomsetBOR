/*
 * RomsetBOR --saves-with-game.
 *
 * Shared implementation for the engine file hooks, save-state slot mapping and
 * the per-game .saveinfo / engine-change backups.  The libretro core never
 * enables the option, so every entry point returns to the original path there.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#define fb_mkdir_one(p) _mkdir(p)
#else
#include <unistd.h>
#define fb_mkdir_one(p) mkdir((p), 0777)
#endif

#include "fb_saves.h"

#define FB_SAVES_PATH_MAX 4096
#define FB_SAVES_STEM_MAX 2048
#define FB_SAVES_ID_MAX   64

static int  fb_saves_option;
static int  fb_saves_bound;
static int  fb_saves_fallback;
static int  fb_saves_fallback_logged;
static int  fb_saves_context_done;

static char fb_saves_engine[FB_SAVES_ID_MAX];
static char fb_saves_normal[FB_SAVES_PATH_MAX];  /* ".../<engine>/Saves/" */
static char fb_saves_pak[FB_SAVES_PATH_MAX];
static char fb_saves_dir[FB_SAVES_PATH_MAX];     /* pak folder, with trailing sep, or "" */
static char fb_saves_stem[FB_SAVES_STEM_MAX];    /* pak base name without ".pak" */

static void (*fb_saves_log_fn)(const char *line);
static void (*fb_saves_notice_fn)(const char *text);

/* ---------------------------------------------------------------- logging */

static void fb_saves_log(const char *fmt, ...)
{
    char line[1200];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (fb_saves_log_fn)
        fb_saves_log_fn(line);
    else
        fprintf(stderr, "[RomsetBOR] %s\n", line);
}

static void fb_saves_notice(const char *text)
{
    if (!text || !text[0])
        return;
    if (fb_saves_notice_fn)
        fb_saves_notice_fn(text);
    else
        fprintf(stderr, "%s\n", text);
}

void fb_saves_set_log(void (*fn)(const char *line))
{
    fb_saves_log_fn = fn;
}

void fb_saves_set_notice(void (*fn)(const char *text))
{
    fb_saves_notice_fn = fn;
}

void fb_saves_mark_fallback(const char *reason)
{
    if (!fb_saves_bound)
        return;
    fb_saves_fallback = 1;
    if (fb_saves_fallback_logged)
        return;
    fb_saves_fallback_logged = 1;
    fb_saves_log("%s; saves for '%s' stay in %s",
                 (reason && reason[0]) ? reason : "the game folder is not writable",
                 fb_saves_stem[0] ? fb_saves_stem : "this game",
                 fb_saves_normal[0] ? fb_saves_normal : "the normal Saves folder");
}

void fb_saves_set_enabled(int enabled)
{
    fb_saves_option = enabled ? 1 : 0;
    if (!fb_saves_option)
        fb_saves_bound = 0;
}

int fb_saves_enabled(void)
{
    return fb_saves_option;
}

int fb_saves_active(void)
{
    return fb_saves_bound && !fb_saves_fallback;
}

int fb_saves_in_fallback(void)
{
    return fb_saves_fallback;
}

/* ------------------------------------------------------------- small utils */

static int fb_ci_equal(const char *a, const char *b)
{
    if (!a || !b)
        return 0;
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

static int fb_ends_with_ci(const char *s, const char *tail)
{
    size_t a, b;
    if (!s || !tail)
        return 0;
    a = strlen(s);
    b = strlen(tail);
    if (a < b)
        return 0;
    return fb_ci_equal(s + a - b, tail);
}

static int fb_path_exists(const char *path)
{
    struct stat st;
    if (!path || !path[0])
        return 0;
    return stat(path, &st) == 0;
}

static int fb_path_is_dir(const char *path)
{
    struct stat st;
    if (!path || !path[0])
        return 0;
    return stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int fb_path_is_file(const char *path)
{
    struct stat st;
    if (!path || !path[0])
        return 0;
    return stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}

static int fb_join2(const char *a, const char *b, char *out, size_t cap)
{
    int n;
    if (!out || cap == 0)
        return 0;
    n = snprintf(out, cap, "%s%s", a ? a : "", b ? b : "");
    return n > 0 && (size_t)n < cap;
}

static int fb_join3(const char *a, const char *b, const char *c, char *out, size_t cap)
{
    int n;
    if (!out || cap == 0)
        return 0;
    n = snprintf(out, cap, "%s%s%s", a ? a : "", b ? b : "", c ? c : "");
    return n > 0 && (size_t)n < cap;
}

static int fb_mkdir_p(const char *dir)
{
    char buf[FB_SAVES_PATH_MAX];
    size_t n, i;

    if (!dir || !dir[0])
        return 1;
    if (fb_path_is_dir(dir))
        return 1;
    if (strlen(dir) >= sizeof(buf))
        return 0;
    strcpy(buf, dir);
    n = strlen(buf);
    while (n > 1 && (buf[n - 1] == '/' || buf[n - 1] == '\\'))
        buf[--n] = 0;
    for (i = 0; i < n; i++)
    {
        if (buf[i] == '/' || buf[i] == '\\')
        {
            char sep;
            if (i == 0 || (i == 1 && buf[0] == '\\'))
                continue;
            if (i == 1 && buf[1] == ':')
                continue;
            if (i == 2 && buf[1] == ':')
                continue;
            sep = buf[i];
            buf[i] = 0;
            if (buf[0] && !(strlen(buf) == 2 && buf[1] == ':'))
            {
                if (fb_mkdir_one(buf) != 0 && !fb_path_is_dir(buf))
                {
                    buf[i] = sep;
                    return 0;
                }
            }
            buf[i] = sep;
        }
    }
    if (buf[0] && fb_mkdir_one(buf) != 0 && !fb_path_is_dir(buf))
        return 0;
    return 1;
}

static int fb_ensure_parent(const char *path)
{
    char buf[FB_SAVES_PATH_MAX];
    char *p, *last = NULL;
    size_t n;

    if (!path || strlen(path) >= sizeof(buf))
        return 0;
    strcpy(buf, path);
    for (p = buf; *p; p++)
        if (*p == '/' || *p == '\\')
            last = p;
    if (!last)
        return 1;
    if (last == buf)
        return 1;
    *last = 0;
    n = strlen(buf);
    if (!n || (n == 2 && buf[1] == ':'))
        return 1;
    return fb_mkdir_p(buf);
}

/* 1 when a '/' or '\' separated part of rel is "..". */
static int fb_rel_has_dotdot(const char *rel)
{
    const char *s = rel;
    while (*s)
    {
        const char *e = s;
        while (*e && *e != '/' && *e != '\\')
            e++;
        if (e - s == 2 && s[0] == '.' && s[1] == '.')
            return 1;
        s = *e ? e + 1 : e;
    }
    return 0;
}

/* 1 when every '/' or '\' separated part of rel is a plain name: not empty, not
 * made of dots and spaces only (no "..", "." or "..."), and without ':'.  One
 * trailing separator is allowed. */
static int fb_rel_names_ok(const char *rel)
{
    const char *s = rel;
    if (!s || !*s)
        return 0;
    while (*s)
    {
        const char *e = s;
        int plain = 0;
        while (*e && *e != '/' && *e != '\\')
        {
            if (*e == ':')
                return 0;
            if (*e != '.' && *e != ' ')
                plain = 1;
            e++;
        }
        if (e == s || !plain)
            return 0;
        s = *e ? e + 1 : e;
    }
    return 1;
}

/* Writes a full copy of src to tmp.  Returns 1 on success; on failure tmp is
 * removed. */
static int fb_copy_to_tmp(const char *src, const char *tmp)
{
    unsigned char buf[65536];
    FILE *in, *out;
    size_t n;
    int ok = 1;

    in = fopen(src, "rb");
    if (!in)
        return 0;
    out = fopen(tmp, "wb");
    if (!out)
    {
        fclose(in);
        return 0;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
    {
        if (fwrite(buf, 1, n, out) != n)
        {
            ok = 0;
            break;
        }
    }
    if (ferror(in))
        ok = 0;
    if (fflush(out) != 0)
        ok = 0;
    if (fclose(out) != 0)
        ok = 0;
    fclose(in);
    if (!ok)
    {
        remove(tmp);
        return 0;
    }
    return 1;
}

/* Copies src to dst.  Never overwrites an existing dst. */
static int fb_copy_file(const char *src, const char *dst)
{
    char tmp[FB_SAVES_PATH_MAX];
    int tn;

    if (!src || !dst || !src[0] || !dst[0])
        return 0;
    if (fb_path_exists(dst))
        return 1;
    if (!fb_path_is_file(src))
        return 0;
    if (!fb_ensure_parent(dst))
        return 0;
    tn = snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    if (tn <= 0 || (size_t)tn >= sizeof(tmp))
        return 0;
    if (!fb_copy_to_tmp(src, tmp))
        return 0;
    if (rename(tmp, dst) != 0)
    {
        remove(tmp);
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------ save name helpers */

static int fb_is_backup_name(const char *name)
{
    const char *p;
    if (!name)
        return 0;
    p = name;
    while ((p = strstr(p, ".bak")) != NULL)
    {
        const char *q = p + 4;
        if (*q == 0)
            return 1;
        if (isdigit((unsigned char)*q))
        {
            while (isdigit((unsigned char)*q))
                q++;
            if (*q == 0)
                return 1;
        }
        p++;
    }
    return 0;
}

static int fb_is_meta_name(const char *name)
{
    if (!name)
        return 1;
    if (fb_ends_with_ci(name, ".saveinfo"))
        return 1;
    if (fb_ends_with_ci(name, ".pak.ini"))
        return 1;
    if (fb_ends_with_ci(name, ".macros.json"))
        return 1;
    if (fb_ends_with_ci(name, ".anybor"))
        return 1;
    if (fb_ends_with_ci(name, ".info.json"))
        return 1;
    if (fb_ends_with_ci(name, ".user.json"))
        return 1;
    if (fb_ends_with_ci(name, ".tmp"))
        return 1;
    if (fb_ends_with_ci(name, ".rbmark"))
        return 1;
    if (fb_is_backup_name(name))
        return 1;
    return 0;
}

/* The game container itself or a program file: never a save. */
static int fb_is_container_name(const char *name)
{
    return fb_ends_with_ci(name, ".pak") || fb_ends_with_ci(name, ".spk") ||
           fb_ends_with_ci(name, ".zip") || fb_ends_with_ci(name, ".exe") ||
           fb_ends_with_ci(name, ".dll") || fb_ends_with_ci(name, ".so");
}

/* A direct file in the pak folder belonging to this game's saves. */
static int fb_is_game_file_name(const char *name)
{
    size_t n = strlen(fb_saves_stem);
    const char *rest;
    if (!name || !fb_saves_stem[0])
        return 0;
    if (strncmp(name, fb_saves_stem, n) != 0 || name[n] != '.')
        return 0;
    rest = name + n + 1;
    /* Never mistake the game container itself or split pak parts for saves. */
    if (fb_is_container_name(name))
        return 0;
    if ((!strncmp(rest, "pak.", 4) || !strncmp(rest, "spk.", 4)))
    {
        const char *q = rest + 4;
        if (*q == 0)
            return 0;
        while (*q && isdigit((unsigned char)*q))
            q++;
        if (*q == 0)
            return 0;
    }
    {
        const char *q = rest;
        if (*q == 0)
            return 0;
        while (*q && isdigit((unsigned char)*q))
            q++;
        if (*q == 0)
            return 0;   /* .001, .002, ... split parts */
    }
    return !fb_is_meta_name(name);
}

/* --------------------------------------------------------- context setup */

static int fb_pak_join(const char *rel, char *out, size_t cap);
static void fb_saves_return_fallback(void);

static int fb_saveinfo_path(char *out, size_t cap)
{
    char rel[FB_SAVES_STEM_MAX + 32];
    int n;
    if (!fb_saves_stem[0])
        return 0;
    n = snprintf(rel, sizeof(rel), "%s.saveinfo", fb_saves_stem);
    if (n <= 0 || (size_t)n >= sizeof(rel))
        return 0;
    return fb_pak_join(rel, out, cap);
}

/* Builds "<pak folder><rel>" (fb_saves_dir ends with a separator). */
static int fb_pak_join(const char *rel, char *out, size_t cap)
{
    return fb_join2(fb_saves_dir, rel, out, cap);
}

static int fb_saveinfo_read(char *id, size_t cap)
{
    char path[FB_SAVES_PATH_MAX];
    char buf[256];
    FILE *f;
    size_t n, i = 0, k = 0;

    if (cap == 0)
        return 0;
    id[0] = 0;
    if (!fb_saveinfo_path(path, sizeof(path)))
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    while (i < n && isspace((unsigned char)buf[i]))
        i++;
    while (i < n && !isspace((unsigned char)buf[i]) && k + 1 < cap)
        id[k++] = buf[i++];
    id[k] = 0;
    return id[0] != 0;
}

/* Replaces dst with src.  Windows rename() does not replace an existing file,
 * so MoveFileEx is used there. */
static int fb_replace_file(const char *src, const char *dst)
{
#ifdef _WIN32
    return MoveFileExA(src, dst, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return rename(src, dst);
#endif
}

/* 0 on success; -1 on error.  The text is written to "<path>.tmp" first and
 * only then replaces path, so an existing file is never truncated in place. */
static int fb_write_text_file(const char *path, const char *text)
{
    char tmp[FB_SAVES_PATH_MAX];
    FILE *f;
    size_t len = strlen(text);
    int ok;

    if (!fb_join2(path, ".tmp", tmp, sizeof(tmp)))
        return -1;
    f = fopen(tmp, "wb");
    if (!f)
        return -1;
    ok = fwrite(text, 1, len, f) == len;
    if (fflush(f) != 0)
        ok = 0;
    if (fclose(f) != 0)
        ok = 0;
    if (!ok || fb_replace_file(tmp, path) != 0)
    {
        remove(tmp);
        return -1;
    }
    return 0;
}

static int fb_saveinfo_write(void)
{
    char path[FB_SAVES_PATH_MAX];
    char text[FB_SAVES_ID_MAX + 8];

    if (!fb_saveinfo_path(path, sizeof(path)))
        return 0;
    snprintf(text, sizeof(text), "%s\n", fb_saves_engine);
    return fb_write_text_file(path, text) == 0;
}

static int fb_backup_tree(const char *dir, const char *suffix);

/* 1 when both files can be read and hold the same bytes. */
static int fb_same_file(const char *a, const char *b)
{
    unsigned char x[4096], y[4096];
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int same = fa && fb;

    while (same)
    {
        size_t na = fread(x, 1, sizeof(x), fa);
        size_t nb = fread(y, 1, sizeof(y), fb);
        if (na != nb || memcmp(x, y, na) != 0)
            same = 0;
        else if (na < sizeof(x))
        {
            if (ferror(fa) || ferror(fb))
                same = 0;
            break;
        }
    }
    if (fa)
        fclose(fa);
    if (fb)
        fclose(fb);
    return same;
}

static int fb_backup_one_file(const char *path, const char *suffix)
{
    char backup[FB_SAVES_PATH_MAX];
    int n;

    if (!fb_path_is_file(path))
        return 1;
    n = snprintf(backup, sizeof(backup), "%s.%s.bak", path, suffix);
    if (n <= 0 || (size_t)n >= sizeof(backup))
        return 0;
    {
        /* Never overwrite a backup.  file.ENGINE.bak is the oldest; changed
         * content goes to file.ENGINE.bak2, .bak3 and so on. */
        char last[FB_SAVES_PATH_MAX];
        int k;
        last[0] = 0;
        for (k = 2; fb_path_exists(backup) && k < 1000; k++)
        {
            snprintf(last, sizeof(last), "%s", backup);
            n = snprintf(backup, sizeof(backup), "%s.%s.bak%d", path, suffix, k);
            if (n <= 0 || (size_t)n >= sizeof(backup))
                return 0;
        }
        if (last[0] && fb_same_file(path, last))
            return 1;
        if (fb_path_exists(backup))
            return 0;
    }
    return fb_copy_file(path, backup);
}

static int fb_backup_tree(const char *dir, const char *suffix)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int ok = 1;

    if (!d)
        return 0;
    while (ok && (e = readdir(d)) != NULL)
    {
        char full[FB_SAVES_PATH_MAX];
        size_t dl;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        dl = strlen(dir);
        if (dl && (dir[dl - 1] == '/' || dir[dl - 1] == '\\'))
            ok = fb_join2(dir, e->d_name, full, sizeof(full));
        else
            ok = fb_join3(dir, "/", e->d_name, full, sizeof(full));
        if (!ok)
            break;
        if (fb_path_is_dir(full))
        {
            ok = fb_backup_tree(full, suffix);
            continue;
        }
        if (fb_is_meta_name(e->d_name))
            continue;
        ok = fb_backup_one_file(full, suffix);
    }
    closedir(d);
    return ok;
}

static void fb_sanitize_suffix(const char *id, char *out, size_t cap)
{
    size_t n = 0;
    if (!out || cap == 0)
        return;
    for (; id && *id && n + 1 < cap; id++)
    {
        unsigned char c = (unsigned char)*id;
        out[n++] = (isalnum(c) || c == '_' || c == '-') ? (char)c : '_';
    }
    if (!n && cap > 1)
        out[n++] = 'o';
    out[n] = 0;
}

static int fb_backup_all(const char *old_id)
{
    char suffix[FB_SAVES_ID_MAX + 4];
    DIR *d;
    struct dirent *e;
    const char *dir = fb_saves_dir[0] ? fb_saves_dir : ".";
    char saveinfo[FB_SAVES_PATH_MAX];
    int ok = 1;

    fb_sanitize_suffix(old_id, suffix, sizeof(suffix));
    if (!fb_saveinfo_path(saveinfo, sizeof(saveinfo)))
        return 0;
    d = opendir(dir);
    if (!d)
        return 0;
    while (ok && (e = readdir(d)) != NULL)
    {
        char full[FB_SAVES_PATH_MAX];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (fb_join2(fb_saves_dir, e->d_name, full, sizeof(full)) == 0)
        {
            ok = 0;
            break;
        }
        if (fb_path_is_dir(full))
        {
            if (!strcmp(e->d_name, fb_saves_stem))
            {
                char probe[FB_SAVES_PATH_MAX];
                /* An unpacked resource folder with the game's name is not a
                 * save folder. */
                if (!fb_join3(full, "/", "data/models.txt", probe, sizeof(probe)))
                    ok = 0;
                else if (!fb_path_exists(probe))
                    ok = fb_backup_tree(full, suffix);
            }
            continue;
        }
        if (strcmp(e->d_name, fb_saves_stem) &&
            strncmp(e->d_name, fb_saves_stem, strlen(fb_saves_stem)) != 0)
            continue;
        if (!strcmp(full, saveinfo))
            continue;
        if (!fb_is_game_file_name(e->d_name))
            continue;
        ok = fb_backup_one_file(full, suffix);
    }
    closedir(d);
    return ok;
}

/* Copies files that are missing in dst_dir from src_dir (used for a script
 * save folder under Saves). */
static int fb_import_tree(const char *src_dir, const char *dst_dir)
{
    DIR *d = opendir(src_dir);
    struct dirent *e;
    int ok = 1;

    if (!d)
        return 1;
    while (ok && (e = readdir(d)) != NULL)
    {
        char src[FB_SAVES_PATH_MAX], dst[FB_SAVES_PATH_MAX];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (!fb_join3(src_dir, "/", e->d_name, src, sizeof(src)) ||
            !fb_join3(dst_dir, "/", e->d_name, dst, sizeof(dst)))
        {
            ok = 0;
            break;
        }
        if (fb_path_is_dir(src))
        {
            ok = fb_import_tree(src, dst);
            continue;
        }
        if (fb_is_meta_name(e->d_name))
            continue;
        if (!fb_path_exists(dst) && fb_path_is_file(src) && !fb_copy_file(src, dst))
            ok = 0;
    }
    closedir(d);
    return ok;
}

/* First use: copy existing files of this game from the normal Saves folder
 * beside the pak when the beside file does not exist yet. */
static int fb_import_normal_saves(void)
{
    DIR *d = opendir(fb_saves_normal);
    struct dirent *e;
    size_t n = strlen(fb_saves_stem);
    int ok = 1;

    if (!d)
        return 1;
    while (ok && (e = readdir(d)) != NULL)
    {
        char src[FB_SAVES_PATH_MAX], dst[FB_SAVES_PATH_MAX];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (fb_ci_equal(e->d_name, "default.cfg"))
            continue;
        if (fb_join2(fb_saves_normal, e->d_name, src, sizeof(src)) == 0)
        {
            ok = 0;
            break;
        }
        if (fb_path_is_dir(src))
        {
            if (!strcmp(e->d_name, fb_saves_stem))
            {
                if (!fb_pak_join(e->d_name, dst, sizeof(dst)))
                    ok = 0;
                else
                    ok = fb_import_tree(src, dst);
            }
            continue;
        }
        if (strncmp(e->d_name, fb_saves_stem, n) != 0 ||
            e->d_name[n] != '.' || !fb_is_game_file_name(e->d_name))
            continue;
        if (!fb_pak_join(e->d_name, dst, sizeof(dst)))
        {
            ok = 0;
            break;
        }
        if (!fb_path_exists(dst) && fb_path_is_file(src) && !fb_copy_file(src, dst))
            ok = 0;
    }
    closedir(d);
    return ok;
}

/* Called on the first per-game save operation.  Records the engine and backs
 * up the files of an earlier engine, or falls back to the normal Saves folder
 * when the pak folder cannot be written. */
static int fb_context_prepare(void)
{
    char old_id[FB_SAVES_ID_MAX];
    char reason[200];

    if (fb_saves_fallback)
        return 0;
    if (fb_saves_context_done)
        return 1;
    fb_saves_context_done = 1;
    if (!fb_saves_bound)
        return 0;

    if (!fb_saveinfo_read(old_id, sizeof(old_id)))
        old_id[0] = 0;

    if (old_id[0] && strcmp(old_id, fb_saves_engine) != 0)
    {
        char old_show[FB_SAVES_ID_MAX];
        char notice[150];
        snprintf(old_show, sizeof(old_show), "%s", old_id);
        if (!fb_backup_all(old_show))
        {
            snprintf(reason, sizeof(reason),
                     "'%s' is not writable for save backups",
                     fb_saves_dir[0] ? fb_saves_dir : ".");
            fb_saves_mark_fallback(reason);
            return 0;
        }
        if (!fb_saveinfo_write())
        {
            snprintf(reason, sizeof(reason),
                     "'%s' is not writable for %s.saveinfo",
                     fb_saves_dir[0] ? fb_saves_dir : ".", fb_saves_stem);
            fb_saves_mark_fallback(reason);
            return 0;
        }
        fb_saves_log("saves for '%s' were written by engine %s; old files backed up as .%s.bak, now using engine %s",
                     fb_saves_stem, old_show, old_show, fb_saves_engine);
        snprintf(notice, sizeof(notice), "Saves: engine %s -> %s (old files backed up)",
                 old_show, fb_saves_engine);
        fb_saves_notice(notice);
    }
    else if (!old_id[0])
    {
        if (!fb_saveinfo_write())
        {
            snprintf(reason, sizeof(reason),
                     "'%s' is not writable for %s.saveinfo",
                     fb_saves_dir[0] ? fb_saves_dir : ".", fb_saves_stem);
            fb_saves_mark_fallback(reason);
            return 0;
        }
    }
    /* The pak folder accepted the saveinfo write, so it is writable again. */
    fb_saves_return_fallback();
    if (!fb_import_normal_saves())
    {
        fb_saves_mark_fallback("the game folder could not be written");
        return 0;
    }
    return 1;
}

/* ------------------------------------------------ fallback copy-back marker */

/* Replaces dst with a copy of src: written to "<dst>.tmp", verified byte for
 * byte, then moved over dst.  dst is untouched on any failure. */
static int fb_replace_copy(const char *src, const char *dst)
{
    char tmp[FB_SAVES_PATH_MAX];
    if (!fb_join2(dst, ".tmp", tmp, sizeof(tmp)))
        return 0;
    if (!fb_copy_to_tmp(src, tmp))
        return 0;
    if (!fb_same_file(src, tmp) || fb_replace_file(tmp, dst) != 0)
    {
        remove(tmp);
        return 0;
    }
    return 1;
}

/* Marker in the normal Saves folder.  One "<pak path>\t<file name>" line per
 * save file that was written there while the pak folder was not writable.
 * Only the marked files are ever copied back; the marker is never a save. */
#define FB_SAVES_MARK_NAME "romsetbor-fallback.rbmark"
#define FB_SAVES_MARK_MAX  (1024 * 1024)

static int fb_split_saves_path(const char *path, const char **rel);
static int fb_is_global_rel(const char *rel);
static int fb_target_rel(const char *rel, char *out, size_t cap);

static int fb_mark_path(char *out, size_t cap)
{
    return fb_join2(fb_saves_normal, FB_SAVES_MARK_NAME, out, cap);
}

/* Paths and file names compare case-insensitively on Windows only. */
static int fb_mark_text_equal(const char *a, const char *b)
{
#ifdef _WIN32
    return fb_ci_equal(a, b);
#else
    return strcmp(a, b) == 0;
#endif
}

/* Reads the marker into a malloc'd, NUL-terminated buffer.  A missing marker
 * reads as empty.  Returns 0 when the marker exists but cannot be read. */
static int fb_mark_load(char **out)
{
    char path[FB_SAVES_PATH_MAX];
    FILE *f;
    long size;
    char *buf;
    size_t n;
    int ok;

    *out = NULL;
    if (!fb_mark_path(path, sizeof(path)))
        return 0;
    f = fopen(path, "rb");
    if (!f)
    {
        if (fb_path_exists(path))
            return 0;
        buf = malloc(1);
        if (!buf)
            return 0;
        buf[0] = 0;
        *out = buf;
        return 1;
    }
    ok = fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 &&
         size <= FB_SAVES_MARK_MAX && fseek(f, 0, SEEK_SET) == 0;
    if (!ok)
    {
        fclose(f);
        return 0;
    }
    buf = malloc((size_t)size + 1);
    if (!buf)
    {
        fclose(f);
        return 0;
    }
    n = fread(buf, 1, (size_t)size, f);
    if (n != (size_t)size || ferror(f))
        ok = 0;
    fclose(f);
    if (!ok)
    {
        free(buf);
        return 0;
    }
    buf[n] = 0;
    *out = buf;
    return 1;
}

/* Replaces the marker with text, or removes it when text is empty.  Only the
 * marker file itself is touched here. */
static int fb_mark_store(const char *text)
{
    char path[FB_SAVES_PATH_MAX];
    if (!fb_mark_path(path, sizeof(path)))
        return 0;
    if (!text[0])
    {
        if (!fb_path_exists(path))
            return 1;
        return remove(path) == 0;
    }
    return fb_write_text_file(path, text) == 0;
}

/* Maps a marker key to its normal-side name (norm) and its pak-side name
 * (trel), both relative to their folder.  A key is a path below the normal
 * Saves folder; a folder has a trailing separator.  Accepted keys:
 *   - a flat save file of this game (the rule that always applied);
 *   - a nested file or a folder under the Saves folder whose last part is not a
 *     meta, backup or container name;
 *   - a save-state file "states/<folder>/state_slot_NN.rbst", which maps to the
 *     slot file beside the pak, "<stem>.state_slot_NN.rbst".
 * Every part must be a plain name, so no key can reach outside its folder.
 * Returns 0 for anything else. */
static int fb_mark_target(const char *key, char *norm, char *trel, size_t cap, int *is_dir)
{
    size_t n;
    const char *last, *p, *sep, *name;
    int slot;

    *is_dir = 0;
    if (!key || !key[0] || !norm || !trel || cap == 0 || strlen(key) >= cap || !fb_saves_stem[0])
        return 0;
    if (strpbrk(key, "\t\r\n"))
        return 0;
    strcpy(norm, key);
    n = strlen(norm);
    while (n > 0 && (norm[n - 1] == '/' || norm[n - 1] == '\\'))
    {
        if (!*is_dir)
            *is_dir = 1;
        norm[--n] = 0;
    }
    if (!n || !fb_rel_names_ok(norm) || fb_rel_has_dotdot(norm))
        return 0;

    if (!strncmp(norm, "states", 6) && (norm[6] == 0 || norm[6] == '/' || norm[6] == '\\'))
    {
        /* Only the state files: folders under states/ are not copied back. */
        if (*is_dir || norm[6] == 0)
            return 0;
        sep = strpbrk(norm + 7, "/\\");
        if (!sep || strpbrk(sep + 1, "/\\"))
            return 0;
        name = sep + 1;
        if (strlen(name) != 18 || strncmp(name, "state_slot_", 11) != 0 ||
            !isdigit((unsigned char)name[11]) || !isdigit((unsigned char)name[12]) ||
            strcmp(name + 13, ".rbst") != 0)
            return 0;
        slot = (name[11] - '0') * 10 + (name[12] - '0');
        if (slot < 1)
            return 0;
        return snprintf(trel, cap, "%s.state_slot_%02d.rbst", fb_saves_stem, slot) > 0 &&
               strlen(trel) < cap;
    }
    if (fb_is_global_rel(norm))
        return 0;
    if (!fb_target_rel(norm, trel, cap))
        return 0;
    last = norm;
    for (p = norm; *p; p++)
        if (*p == '/' || *p == '\\')
            last = p + 1;
    if (fb_is_meta_name(last) || fb_is_container_name(last))
        return 0;
    /* A flat file keeps the rule it always had: a save of this game. */
    if (!*is_dir && last == norm && !fb_is_game_file_name(trel))
        return 0;
    return 1;
}

/* Records one normal-Saves key (see fb_mark_target) written in fallback.  An
 * entry for another pak with the same key is dropped, because the normal
 * file now holds the data of this pak. */
static void fb_saves_note_key(const char *key)
{
    char norm[FB_SAVES_PATH_MAX], trel[FB_SAVES_PATH_MAX], canon[FB_SAVES_PATH_MAX + 1];
    char *buf = NULL, *out, *p, *next;
    int found = 0, changed = 0, is_dir = 0;
    size_t len = 0, cap;

    if (!fb_mark_target(key, norm, trel, sizeof(trel), &is_dir))
        return;
    snprintf(canon, sizeof(canon), "%s%s", norm, is_dir ? "/" : "");
    if (strpbrk(fb_saves_pak, "\t\r\n"))
    {
        fb_saves_log("'%s' could not be marked for copy-back: the pak path has a control character",
                     fb_saves_pak);
        return;
    }
    if (!fb_mark_load(&buf))
    {
        fb_saves_log("could not read the fallback marker in %s; '%s' is not marked", fb_saves_normal, canon);
        return;
    }
    cap = strlen(buf) + strlen(fb_saves_pak) + strlen(canon) + 8;
    out = malloc(cap);
    if (!out)
    {
        free(buf);
        return;
    }
    out[0] = 0;
    for (p = buf; *p; p = next)
    {
        char *nl = strchr(p, '\n');
        char *tab;
        next = nl ? nl + 1 : p + strlen(p);
        if (nl)
            *nl = 0;
        tab = strrchr(p, '\t');
        if (!tab || tab == p || !tab[1])
        {
            changed = 1;   /* malformed line: drop */
            continue;
        }
        *tab = 0;
        if (fb_mark_text_equal(tab + 1, canon))
        {
            if (fb_mark_text_equal(p, fb_saves_pak))
                found = 1;
            else
            {
                changed = 1;
                fb_saves_log("'%s' was also marked for '%s'; that mark is dropped because the file now belongs to this pak",
                             canon, p);
                continue;
            }
        }
        len += (size_t)snprintf(out + len, cap - len, "%s\t%s\n", p, tab + 1);
    }
    if (!found)
    {
        len += (size_t)snprintf(out + len, cap - len, "%s\t%s\n", fb_saves_pak, canon);
        changed = 1;
    }
    if (changed && !fb_mark_store(out))
        fb_saves_log("could not write the fallback marker for '%s'; it is not copied back later", canon);
    free(out);
    free(buf);
}

/* Fallback only: notes a file or folder that was written or made under the
 * normal Saves folder, so that it is copied back to the game folder later.
 * Anything outside that folder, or not accepted by fb_mark_target, is ignored. */
void fb_saves_note_fallback(const char *path)
{
    const char *rel;
    char key[FB_SAVES_PATH_MAX];
    size_t n;
    int is_dir;

    if (!fb_saves_fallback || !fb_split_saves_path(path, &rel))
        return;
    if (strlen(rel) + 2 > sizeof(key))
        return;
    is_dir = fb_path_is_dir(path);
    if (!is_dir && !fb_path_is_file(path))
        return;
    strcpy(key, rel);
    n = strlen(key);
    while (n > 0 && (key[n - 1] == '/' || key[n - 1] == '\\'))
        key[--n] = 0;
    if (is_dir)
    {
        key[n++] = '/';
        key[n] = 0;
    }
    fb_saves_note_key(key);
}

/* Decides one marked file of this pak.  Returns 1 when the entry can be
 * dropped from the marker and 0 when it must stay for a later run.  Files are
 * only ever copied or backed up here, never deleted. */
static int fb_mark_copy_back(const char *key, int *copied)
{
    char norm[FB_SAVES_PATH_MAX], trel[FB_SAVES_PATH_MAX];
    char normal[FB_SAVES_PATH_MAX], target[FB_SAVES_PATH_MAX];
    struct stat sn, st;
    int is_dir = 0;

    if (!fb_mark_target(key, norm, trel, sizeof(trel), &is_dir))
        return 1;
    if (!fb_join2(fb_saves_normal, norm, normal, sizeof(normal)) ||
        !fb_join2(fb_saves_dir, trel, target, sizeof(target)))
        return 0;
    if (is_dir)
    {
        /* A folder is only ever created here, never removed or replaced. */
        if (!fb_path_is_dir(normal))
            return 0;
        if (fb_path_exists(target))
            return fb_path_is_dir(target);
        if (!fb_mkdir_p(target))
            return 0;
        *copied = 1;
        return 1;
    }
    if (!fb_path_is_file(normal))
        return 0;
    if (!fb_path_exists(target))
    {
        if (!fb_copy_file(normal, target))
            return 0;
        *copied = 1;
        return 1;
    }
    if (!fb_path_is_file(target))
        return 0;
    if (fb_same_file(normal, target))
        return 1;
    if (stat(normal, &sn) != 0 || stat(target, &st) != 0)
        return 0;
    /* The pak copy is as new as the fallback copy: it is the newer one. */
    if (sn.st_mtime <= st.st_mtime)
        return 1;
    if (!fb_backup_one_file(target, "fallback"))
        return 0;
    if (!fb_replace_copy(normal, target))
        return 0;
    *copied = 1;
    return 1;
}

/* Runs once the pak folder is writable.  Copies each marked fallback file back
 * and drops its marker entry, but only after that step has succeeded.  Errors
 * leave the files and the marker as they were; they never abort the save path. */
static void fb_saves_return_fallback(void)
{
    char *buf = NULL, *out, *p, *next;
    size_t cap;
    size_t len = 0;
    int changed = 0, copied = 0;

    if (!fb_saves_bound || fb_saves_fallback)
        return;
    if (!fb_mark_load(&buf))
    {
        fb_saves_log("could not read the fallback marker in %s; fallback saves stay there",
                     fb_saves_normal);
        return;
    }
    if (!buf[0])
    {
        free(buf);
        return;
    }
    cap = strlen(buf) + 2;
    out = malloc(cap);
    if (!out)
    {
        free(buf);
        return;
    }
    out[0] = 0;
    for (p = buf; *p; p = next)
    {
        char *nl = strchr(p, '\n');
        char *tab;
        int drop;
        int did_copy = 0;

        next = nl ? nl + 1 : p + strlen(p);
        if (nl)
            *nl = 0;
        if (!*p)
            continue;
        tab = strrchr(p, '\t');
        if (!tab || tab == p || !tab[1])
        {
            changed = 1;   /* malformed line: drop */
            continue;
        }
        *tab = 0;
        if (!fb_mark_text_equal(p, fb_saves_pak))
            drop = 0;   /* another pak's mark: not ours to touch */
        else
        {
            drop = fb_mark_copy_back(tab + 1, &did_copy);
            if (did_copy)
            {
                copied = 1;
                fb_saves_log("fallback save '%s' copied back to %s", tab + 1, fb_saves_dir);
            }
            else if (!drop)
                fb_saves_log("fallback save '%s' could not be copied back; it stays in %s",
                             tab + 1, fb_saves_normal);
        }
        if (drop)
        {
            changed = 1;
            continue;
        }
        len += (size_t)snprintf(out + len, cap - len, "%s\t%s\n", p, tab + 1);
    }
    if (changed && !fb_mark_store(out))
        fb_saves_log("could not update the fallback marker in %s", fb_saves_normal);
    if (copied)
        fb_saves_notice("Saves: fallback saves copied back to the game folder");
    free(out);
    free(buf);
}

/* --------------------------------------------------------- path mapping */

static int fb_split_saves_path(const char *path, const char **rel)
{
    size_t n;
    const char *r;

    if (!path || !fb_saves_normal[0] || !fb_saves_bound)
        return 0;
    n = strlen(fb_saves_normal);
    if (strncmp(path, fb_saves_normal, n) != 0)
        return 0;
    r = path + n;
    while (*r == '/' || *r == '\\')
        r++;
    if (!*r)
        return 0;
    *rel = r;
    return 1;
}

static int fb_is_global_rel(const char *rel)
{
    if (fb_ci_equal(rel, "default.cfg"))
        return 1;
    if (!strncmp(rel, "states/", 7) || !strncmp(rel, "states\\", 7))
        return 1;
    if (!strncmp(rel, "state_slot_", 11))
        return 1;
    return 0;
}

static int fb_target_rel(const char *rel, char *out, size_t cap)
{
    size_t n = strlen(fb_saves_stem);
    int same_prefix;
    int w;

    if (!n || !rel || !rel[0])
        return 0;
    same_prefix = strncmp(rel, fb_saves_stem, n) == 0 &&
                  (rel[n] == 0 || rel[n] == '.' || rel[n] == '/' || rel[n] == '\\');
    if (same_prefix)
        w = snprintf(out, cap, "%s", rel);
    else
        w = snprintf(out, cap, "%s.%s", fb_saves_stem, rel);
    return w > 0 && (size_t)w < cap;
}

int fb_saves_map_path(const char *path, int is_write, int is_dir,
                      char *out, size_t out_size)
{
    const char *rel;
    char trel[FB_SAVES_PATH_MAX];
    char target[FB_SAVES_PATH_MAX];

    if (!fb_saves_active() || !path || !out || out_size == 0)
        return 0;
    if (!fb_split_saves_path(path, &rel))
        return 0;
    if (fb_is_global_rel(rel))
        return 0;
    /* A ".." part would let the mapped path leave the pak folder. */
    if (fb_rel_has_dotdot(rel))
        return 0;
    if (!fb_target_rel(rel, trel, sizeof(trel)))
    {
        fb_saves_mark_fallback("a save path is too long");
        return 0;
    }
    if (!fb_pak_join(trel, target, sizeof(target)) || strlen(target) >= out_size)
    {
        fb_saves_mark_fallback("a save path is too long");
        return 0;
    }
    if (!fb_context_prepare())
        return 0;

    if (!is_dir)
    {
        if (strcmp(path, target) != 0 && !fb_path_exists(target) &&
            fb_path_is_file(path))
        {
            if (!fb_copy_file(path, target))
            {
                fb_saves_mark_fallback("the game folder could not be written");
                return 0;
            }
        }
        if (is_write && !fb_ensure_parent(target))
        {
            fb_saves_mark_fallback("the game folder could not be written");
            return 0;
        }
    }
    else if (is_write && !fb_ensure_parent(target))
    {
        fb_saves_mark_fallback("the game folder could not be written");
        return 0;
    }

    strcpy(out, target);
    return 1;
}

int fb_saves_state_slot_path(int slot, const char *normal_path, int create,
                             char *out, size_t out_size)
{
    char rel[FB_SAVES_PATH_MAX];
    char target[FB_SAVES_PATH_MAX];
    int n;

    (void)create;
    if (!fb_saves_active() || !out || out_size == 0 || slot < 1 || slot > 99)
        return 0;
    n = snprintf(rel, sizeof(rel), "%s.state_slot_%02d.rbst",
                 fb_saves_stem, slot);
    if (n <= 0 || (size_t)n >= sizeof(rel))
    {
        fb_saves_mark_fallback("a save-state path is too long");
        return 0;
    }
    if (!fb_pak_join(rel, target, sizeof(target)) || strlen(target) >= out_size)
    {
        fb_saves_mark_fallback("a save-state path is too long");
        return 0;
    }
    if (!fb_context_prepare())
        return 0;
    if (normal_path && normal_path[0] && strcmp(normal_path, target) != 0 &&
        !fb_path_exists(target) && fb_path_is_file(normal_path))
    {
        if (!fb_copy_file(normal_path, target))
        {
            fb_saves_mark_fallback("the game folder could not be written");
            return 0;
        }
    }
    strcpy(out, target);
    return 1;
}

/* ----------------------------------------------------------- bind / unbind */

int fb_saves_bind(const char *engine_id, const char *engine_root,
                  const char *content_path, int is_folder, int from_zip)
{
    const char *base, *p, *last = NULL, *dot = NULL;
    size_t len, base_len, stem_len, root_len;

    fb_saves_bound = 0;
    fb_saves_fallback = 0;
    fb_saves_fallback_logged = 0;
    fb_saves_context_done = 0;
    fb_saves_engine[0] = 0;
    fb_saves_normal[0] = 0;
    fb_saves_pak[0] = 0;
    fb_saves_dir[0] = 0;
    fb_saves_stem[0] = 0;

    if (!fb_saves_option || is_folder || from_zip)
        return 0;
    if (!engine_id || !engine_id[0] || !engine_root || !engine_root[0] ||
        !content_path || !content_path[0])
        return 0;
    if (strlen(engine_id) >= sizeof(fb_saves_engine) ||
        strlen(content_path) >= sizeof(fb_saves_pak))
        return 0;

    root_len = strlen(engine_root);
    if (root_len + 7 >= sizeof(fb_saves_normal))
        return 0;
    snprintf(fb_saves_normal, sizeof(fb_saves_normal), "%s%sSaves/", engine_root,
             (engine_root[root_len - 1] == '/' || engine_root[root_len - 1] == '\\')
                 ? "" : "/");

    snprintf(fb_saves_pak, sizeof(fb_saves_pak), "%s", content_path);
    base = fb_saves_pak;
    for (p = fb_saves_pak; *p; p++)
        if (*p == '/' || *p == '\\')
        {
            last = p;
            base = p + 1;
        }
    if (last)
    {
        len = (size_t)(last - fb_saves_pak) + 1;
        if (len >= sizeof(fb_saves_dir))
            return 0;
        memcpy(fb_saves_dir, fb_saves_pak, len);
        fb_saves_dir[len] = 0;
    }
    else
        fb_saves_dir[0] = 0;

    base_len = strlen(base);
    if (base_len == 0)
        return 0;
    /* Strip only the real extension: the last dot of the file name. */
    for (p = base; *p; p++)
        if (*p == '.')
            dot = p;
    stem_len = (dot && dot > base) ? (size_t)(dot - base) : base_len;
    if (stem_len == 0 || stem_len >= sizeof(fb_saves_stem))
        return 0;
    memcpy(fb_saves_stem, base, stem_len);
    fb_saves_stem[stem_len] = 0;

    snprintf(fb_saves_engine, sizeof(fb_saves_engine), "%s", engine_id);
    fb_saves_bound = 1;
    return 1;
}

void fb_saves_unbind(void)
{
    fb_saves_bound = 0;
    fb_saves_fallback = 0;
    fb_saves_fallback_logged = 0;
    fb_saves_context_done = 0;
    fb_saves_engine[0] = 0;
    fb_saves_normal[0] = 0;
    fb_saves_pak[0] = 0;
    fb_saves_dir[0] = 0;
    fb_saves_stem[0] = 0;
}

/* ------------------------------------------------------------ engine hooks */

FILE *fb_saves_fopen(const char *path, const char *mode)
{
    char mapped[FB_SAVES_PATH_MAX];
    int is_write = 0;
    FILE *f;

    if (mode && (strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+')))
        is_write = 1;
    if (fb_saves_map_path(path, is_write, 0, mapped, sizeof(mapped)))
    {
        f = fopen(mapped, mode ? mode : "rb");
        if (f || !is_write)
            return f;
        if (!fb_saves_fallback)
        {
            fb_saves_mark_fallback("the game folder is not writable");
            f = fopen(path, mode ? mode : "rb");
            if (f)
                fb_saves_note_fallback(path);
            return f;
        }
        return f;
    }
    f = fopen(path, mode ? mode : "rb");
    if (f && is_write)
        fb_saves_note_fallback(path);
    return f;
}

int fb_saves_remove(const char *path)
{
    char mapped[FB_SAVES_PATH_MAX];
    if (fb_saves_map_path(path, 1, 0, mapped, sizeof(mapped)))
        return remove(mapped);
    return remove(path);
}

int fb_saves_rename(const char *oldpath, const char *newpath)
{
    char mapped_old[FB_SAVES_PATH_MAX];
    char mapped_new[FB_SAVES_PATH_MAX];
    int has_old = fb_saves_map_path(oldpath, 1, 0, mapped_old, sizeof(mapped_old));
    int has_new = fb_saves_map_path(newpath, 1, 0, mapped_new, sizeof(mapped_new));
    int rc;

    if (has_old && has_new)
        return rename(mapped_old, mapped_new);
    if (has_old)
        rc = rename(mapped_old, newpath);
    else if (has_new)
        rc = rename(oldpath, mapped_new);
    else
        rc = rename(oldpath, newpath);
    /* A file moved into the normal Saves folder in fallback is a fallback write. */
    if (rc == 0 && !has_new)
        fb_saves_note_fallback(newpath);
    return rc;
}

DIR *fb_saves_opendir(const char *path)
{
    char mapped[FB_SAVES_PATH_MAX];
    if (fb_saves_map_path(path, 0, 1, mapped, sizeof(mapped)))
        return opendir(mapped);
    return opendir(path);
}

int fb_saves_mkdir(const char *path)
{
    char mapped[FB_SAVES_PATH_MAX];
    int rc;
    if (fb_saves_map_path(path, 1, 1, mapped, sizeof(mapped)))
    {
        rc = fb_mkdir_one(mapped);
        if (rc != 0 && !fb_path_is_dir(mapped) && !fb_saves_fallback)
        {
            fb_saves_mark_fallback("the game folder is not writable");
            rc = fb_mkdir_one(path);
            if (rc == 0)
                fb_saves_note_fallback(path);
        }
        return rc;
    }
    rc = fb_mkdir_one(path);
    if (rc == 0)
        fb_saves_note_fallback(path);
    return rc;
}
