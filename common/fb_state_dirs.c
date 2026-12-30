/*
 * RomsetBOR - per-game save-state folders (see fb_state_dirs.h).
 */
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64    /* paks over 2 GiB on 32-bit Unix builds */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#define dirs_mkdir(p) _mkdir(p)
#else
#include <unistd.h>
#define dirs_mkdir(p) mkdir(p, 0777)
#endif

#include "fb_state_dirs.h"
#include "fb_saves.h"
#include "fb_savestate.h"

#define DIRS_PATH 1200
#define DIRS_NAME_MAX 24                     /* keeps Windows paths short */
#define DIRS_MAX_DIRECTORY (32u * 1024u * 1024u)

/* ---- content key -------------------------------------------------------- */

static uint64_t fnv_add(uint64_t h, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;
    while (n--)
    {
        h ^= *p++;
        h *= 1099511628211ULL;
    }
    return h;
}

#define FNV_START 14695981039346656037ULL

static int dirs_seek(FILE *f, int64_t off, int whence)
{
#ifdef _WIN32
    return _fseeki64(f, off, whence);
#else
    return fseeko(f, (off_t)off, whence);
#endif
}

static uint32_t rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* A standard "PACK" file: size + directory table, the same content definition
 * as the known-game fingerprint. 0 for anything else. */
static int key_from_pak(const char *path, uint64_t *key)
{
    unsigned char head[8], tail[4], size_le[8], buf[16384];
    int64_t size;
    uint64_t directory, left, h;
    FILE *f = fopen(path, "rb");
    int i, ok = 0;

    if (!f)
        return 0;
    if (fread(head, 1, 8, f) != 8 || memcmp(head, "PACK", 4) != 0 || rd32(head + 4) != 0 ||
        dirs_seek(f, 0, SEEK_END) != 0)
        goto done;
#ifdef _WIN32
    size = (int64_t)_ftelli64(f);
#else
    size = (int64_t)ftello(f);
#endif
    if (size < 13 || dirs_seek(f, size - 4, SEEK_SET) != 0 || fread(tail, 1, 4, f) != 4)
        goto done;
    directory = rd32(tail);
    if (directory < 8 || directory >= (uint64_t)size - 4)
        goto done;
    left = (uint64_t)size - 4 - directory;
    if (left > DIRS_MAX_DIRECTORY || dirs_seek(f, (int64_t)directory, SEEK_SET) != 0)
        goto done;
    for (i = 0; i < 8; i++)
        size_le[i] = (unsigned char)((uint64_t)size >> (8 * i));
    h = fnv_add(FNV_START, size_le, 8);
    while (left)
    {
        size_t want = left < sizeof(buf) ? (size_t)left : sizeof(buf);
        if (fread(buf, 1, want, f) != want)
            goto done;
        h = fnv_add(h, buf, want);
        left -= want;
    }
    *key = h;
    ok = 1;
done:
    fclose(f);
    return ok;
}

/* Fallback: the absolute path, with one spelling per file. */
static uint64_t key_from_path(const char *path)
{
    char full[4096];
    size_t n;

#ifdef _WIN32
    if (!_fullpath(full, path, sizeof(full)))
        snprintf(full, sizeof(full), "%s", path);
    for (n = 0; full[n]; n++)
        full[n] = full[n] == '\\' ? '/' : (char)tolower((unsigned char)full[n]);
#else
    if (!realpath(path, full))
        snprintf(full, sizeof(full), "%s", path);
    n = strlen(full);
#endif
    while (n > 1 && full[n - 1] == '/')
        full[--n] = 0;
    return fnv_add(fnv_add(FNV_START, "path\n", 5), full, n);
}

static uint64_t content_key(const char *content)
{
    uint64_t key;
    return key_from_pak(content, &key) ? key : key_from_path(content);
}

/* File name without folder or extension, reduced to plain characters. */
static void readable_name(const char *content, char *out, size_t cap)
{
    const char *base = content, *p, *end;
    size_t n = 0;
    struct stat st;

    for (p = content; *p; p++)
        if ((*p == '/' || *p == '\\') && p[1] && p[1] != '/' && p[1] != '\\')
            base = p + 1;
    end = base + strcspn(base, "/\\");
    if (!(stat(content, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR))
    {
        const char *dot = NULL;
        for (p = base; p < end; p++)
            if (*p == '.')
                dot = p;
        if (dot && dot > base)
            end = dot;
    }
    for (p = base; p < end && n + 1 < cap && n < DIRS_NAME_MAX; p++)
    {
        unsigned char c = (unsigned char)*p;
        out[n++] = (isalnum(c) && c < 128) || strchr(" ._()[]-", c) ? (char)c : '_';
    }
    while (n && (out[n - 1] == ' ' || out[n - 1] == '.'))
        n--;
    if (!n)
        out[n++] = 'g';
    out[n] = 0;
}

/* ---- folders ------------------------------------------------------------ */

static int ends_with(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcmp(s + a - b, tail);
}

/* The folder below <saves>/states whose name ends with `tail` (the first in
 * name order), whatever readable name it was created with. */
static int find_dir(const char *states, const char *tail, char *name, size_t cap)
{
    DIR *d = opendir(states);
    struct dirent *e;
    int found = 0;

    if (!d)
        return 0;
    while ((e = readdir(d)) != NULL)
        if (ends_with(e->d_name, tail) && strlen(e->d_name) < cap &&
            (!found || strcmp(e->d_name, name) < 0))
        {
            strcpy(name, e->d_name);
            found = 1;
        }
    closedir(d);
    return found;
}

/* 1 if `path` is a state file; *mine says whether it is this game's. */
static int read_identity(const char *path, const fb_state_game *game, int *mine)
{
    /* magic, version, engine_id[16], pak_hash, pak_size (fb_state_file_header) */
    unsigned char head[40];
    char id[17];
    uint64_t hash = 0, size = 0;
    FILE *f = fopen(path, "rb");
    size_t got;
    int k;

    if (mine)
        *mine = 0;
    if (!f)
        return 0;
    got = fread(head, 1, sizeof(head), f);
    fclose(f);
    if (got != sizeof(head) || rd32(head) != FB_STATE_FILE_MAGIC)
        return 0;
    memcpy(id, head + 8, 16);
    id[16] = 0;
    for (k = 7; k >= 0; k--)
    {
        hash = (hash << 8) | head[24 + k];
        size = (size << 8) | head[32 + k];
    }
    if (mine)
        *mine = !strncmp(id, game->engine_id, 16) && hash == game->hash && size == game->size;
    return 1;
}

static int game_dir(const fb_state_game *game, int create, char *out, size_t out_size)
{
    char states[DIRS_PATH], name[256], tail[64], readable[DIRS_NAME_MAX + 1], path[DIRS_PATH];
    uint64_t key;
    int slot, mine, other_content = 0, pass;

    if (!game || !game->saves_dir || !game->saves_dir[0] || !game->content || !game->content[0])
        return 0;
    key = content_key(game->content);
    snprintf(states, sizeof(states), "%sstates", game->saves_dir);
    snprintf(tail, sizeof(tail), "-%016llx%s", (unsigned long long)key,
             strstr(game->engine_id, "_webm") ? "_webm" : "");

    for (pass = 0; pass < 2; pass++)
    {
        if (!find_dir(states, tail, name, sizeof(name)))
        {
            readable_name(game->content, readable, sizeof(readable));
            snprintf(name, sizeof(name), "%s%s", readable, tail);
        }
        if ((size_t)snprintf(out, out_size, "%s/%s", states, name) >= out_size)
            return 0;
        if (pass)
            break;
        /* The key is not the whole content: a file patched without changing
         * sizes, or a folder that was updated, must not take over these slots. */
        for (slot = 1; slot <= FB_STATE_SLOTS && !other_content; slot++)
        {
            snprintf(path, sizeof(path), "%s/state_slot_%02d.rbst", out, slot);
            if (read_identity(path, game, &mine) && !mine)
                other_content = 1;
        }
        if (!other_content)
            break;
        snprintf(tail + strlen(tail), sizeof(tail) - strlen(tail), "~%08x",
                 (unsigned)(game->hash ^ (game->hash >> 32)));
    }
    if (create)
    {
        dirs_mkdir(states);
        dirs_mkdir(out);
    }
    return 1;
}

static int slot_path_normal(const fb_state_game *game, int slot, int create,
                            char *out, size_t out_size)
{
    char dir[DIRS_PATH];
    if (slot < 1 || slot > FB_STATE_SLOTS || !game_dir(game, create, dir, sizeof(dir)))
        return 0;
    return (size_t)snprintf(out, out_size, "%s/state_slot_%02d.rbst", dir, slot) < out_size;
}

int fb_state_dirs_slot_path(const fb_state_game *game, int slot, int create,
                            char *out, size_t out_size)
{
    char normal[DIRS_PATH];
    if (fb_saves_active() &&
        slot_path_normal(game, slot, 0, normal, sizeof(normal)) &&
        fb_saves_state_slot_path(slot, normal, create, out, out_size))
        return 1;
    return slot_path_normal(game, slot, create, out, out_size);
}

/* ---- writing ------------------------------------------------------------ */

int fb_state_dirs_write_file(const char *path, const void *head, size_t head_size,
                             const void *body, size_t body_size)
{
    char tmp[DIRS_PATH + 8];
    FILE *f;
    int ok;

    if ((size_t)snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= sizeof(tmp))
        return 0;
    f = fopen(tmp, "wb");
    if (!f)
        return 0;
    ok = fwrite(head, 1, head_size, f) == head_size &&
         fwrite(body, 1, body_size, f) == body_size && fflush(f) == 0;
#ifdef _WIN32
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    if (fclose(f) != 0)
        ok = 0;
#ifdef _WIN32
    ok = ok && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
    ok = ok && rename(tmp, path) == 0;
#endif
    if (!ok)
        remove(tmp);
    else
        fb_saves_note_fallback(path);
    return ok;
}

/* ---- older locations ---------------------------------------------------- */

static int copy_file(const char *from, const char *to)
{
    FILE *f = fopen(from, "rb");
    unsigned char *data = NULL;
    long size;
    int ok = 0;

    if (!f)
        return 0;
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (data = (unsigned char *)malloc((size_t)size)) != NULL &&
        fread(data, 1, (size_t)size, f) == (size_t)size)
        ok = fb_state_dirs_write_file(to, data, (size_t)size, data, 0);
    free(data);
    fclose(f);
    return ok;
}

int fb_state_dirs_import(const fb_state_game *game, int slot, char *from, size_t from_size)
{
    char target[DIRS_PATH], path[DIRS_PATH], best[DIRS_PATH], states[DIRS_PATH];
    struct stat st;
    time_t best_time = 0;
    DIR *d;
    struct dirent *e;
    int mine;

    if (!fb_state_dirs_slot_path(game, slot, 0, target, sizeof(target)) ||
        stat(target, &st) == 0)
        return 0;
    best[0] = 0;
    /* the shared slot of older releases */
    snprintf(path, sizeof(path), "%sstate_slot_%02d.rbst", game->saves_dir, slot);
    if (read_identity(path, game, &mine) && mine && stat(path, &st) == 0)
    {
        snprintf(best, sizeof(best), "%s", path);
        best_time = st.st_mtime;
    }
    /* a ZIP that was moved or renamed. Not for an unpacked folder: its states
     * hold the old file paths and cannot be loaded from the new place. */
    snprintf(states, sizeof(states), "%sstates", game->saves_dir);
    if (!(stat(game->content, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR) &&
        (d = opendir(states)) != NULL)
    {
        while ((e = readdir(d)) != NULL)
        {
            if (e->d_name[0] == '.' ||
                (size_t)snprintf(path, sizeof(path), "%s/%s/state_slot_%02d.rbst",
                                 states, e->d_name, slot) >= sizeof(path))
                continue;
            if (read_identity(path, game, &mine) && mine && stat(path, &st) == 0 &&
                (!best[0] || st.st_mtime > best_time))
            {
                snprintf(best, sizeof(best), "%s", path);
                best_time = st.st_mtime;
            }
        }
        closedir(d);
    }
    if (!best[0] || !fb_state_dirs_slot_path(game, slot, 1, target, sizeof(target)) ||
        !copy_file(best, target))
        return 0;
    if (from && from_size)
        snprintf(from, from_size, "%s", best);
    return 1;
}

int fb_state_dirs_has_game(const char *saves_dir, const char *content)
{
    char states[DIRS_PATH], path[DIRS_PATH], key[32];
    DIR *d;
    struct dirent *e;
    struct stat st;
    int slot, found = 0;

    if (!saves_dir || !content || !content[0])
        return 0;
    snprintf(states, sizeof(states), "%sstates", saves_dir);
    if ((d = opendir(states)) == NULL)
        return 0;
    snprintf(key, sizeof(key), "-%016llx", (unsigned long long)content_key(content));
    while (!found && (e = readdir(d)) != NULL)
    {
        if (!strstr(e->d_name, key))
            continue;
        for (slot = 1; slot <= FB_STATE_SLOTS && !found; slot++)
        {
            if ((size_t)snprintf(path, sizeof(path), "%s/%s/state_slot_%02d.rbst",
                                 states, e->d_name, slot) < sizeof(path) &&
                stat(path, &st) == 0)
                found = 1;
        }
    }
    closedir(d);
    return found;
}
