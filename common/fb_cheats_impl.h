/*
 * RomsetBOR - direct gameplay cheats, secret-character unlock and --start-as.
 *
 * Included after the engine headers in the supported engines' openbor.c.
 * It sees that engine's real globals, entities and model cache directly. The
 * per-engine partial link makes every symbol private to that engine.
 */

#ifndef FB_CHEATS_IMPL_H
#define FB_CHEATS_IMPL_H

#include "fb_engine.h"
#include "ob_json.h"
#include <ctype.h>
#include <stdlib.h>
#ifdef _WIN32
#include <process.h>
#define fb_getpid _getpid
#else
#include <unistd.h>
#define fb_getpid getpid
#endif

/* Declared in the engine's utils.h; used so the lines reach OpenBorLog.txt. */
void writeToLogFile(const char *msg, ...);

/* Declared in fb_saves_engine.h; repeated so this file compiles without it. */
int fb_saves_remove(const char *path);
int fb_saves_rename(const char *oldpath, const char *newpath);

/* Engine globals that the older headers do not declare. */
extern int credits;
extern entity **ent_list;
extern int ent_max;
extern int allow_secret_chars;
extern int bonus;
extern int noshare;
extern int PLAYER_LIVES;
extern int CONTINUES;
extern int endgame;
extern s_level *level;
extern int current_level;
extern entity *self;
extern s_player player[MAX_PLAYERS];
extern s_savelevel *savelevel;
extern s_set_entry *levelsets;
extern int num_difficulties;
#if OB_ENGINE_NUM == 8025
extern uint64_t models_cached;
#else
extern unsigned int models_cached;
#endif
/* Engine clock (older engines use `time`; 3711 renames it with a macro). */
#if OB_ENGINE_NUM <= 4153
extern unsigned int time;
#elif OB_ENGINE_NUM == 8025
extern uint64_t _time;
#else
extern unsigned int _time;
#endif
#if OB_ENGINE_NUM >= 7555
extern s_global_config global_config;
#else
extern int livescheat;
extern int creditscheat;
extern int healthcheat;
extern int ammocheat;
#endif

static char fb_missing_asset[512];

static int fb_ci_contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n)
        return 1;
    for (; hay && *hay; hay++)
    {
        size_t i;
        for (i = 0; i < n; i++)
        {
            if (!hay[i] || tolower((unsigned char)hay[i]) != tolower((unsigned char)needle[i]))
                break;
        }
        if (i == n)
            return 1;
    }
    return 0;
}

/* Strips leading/trailing whitespace and stray quotes from a model name. */
static void fb_clean_model_name(const char *in, char *out, size_t cap)
{
    size_t len = 0;
    size_t start = 0;
    if (!out || cap == 0)
        return;
    if (!in)
        in = "";
    while (*in && isspace((unsigned char)*in))
        in++;
    while (*in && len + 1 < cap)
        out[len++] = *in++;
    while (len > 0 && (isspace((unsigned char)out[len - 1]) || out[len - 1] == '"'))
        len--;
    out[len] = 0;
    while (out[start] && (isspace((unsigned char)out[start]) || out[start] == '"'))
        start++;
    if (start > 0)
        memmove(out, out + start, strlen(out + start) + 1);
}

static int fb_names_equal_ci(const char *a, const char *b)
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

static int fb_names_equal_relaxed(const char *a, const char *b)
{
    char ca[128], cb[128];
    fb_clean_model_name(a, ca, sizeof(ca));
    fb_clean_model_name(b, cb, sizeof(cb));
    return ca[0] && cb[0] && fb_names_equal_ci(ca, cb);
}

static int fb_pak_file_exists(const char *path)
{
    static const char *const exts[] = { ".gif", ".png", ".bmp", ".pcx", ".jpg", ".jpeg", ".tga", NULL };
    char candidate[1024];
    int i;
    const char *slash, *dot;

    if (!path || !path[0])
        return 1;
    if (testpackfile((char *)path, packfile) >= 0)
        return 1;
    slash = strrchr(path, '/');
    {
        const char *bs = strrchr(path, '\\');
        if (bs && (!slash || bs > slash))
            slash = bs;
    }
    dot = strrchr(path, '.');
    if (dot && slash && dot < slash)
        dot = NULL;
    if (dot)
        return 0;
    for (i = 0; exts[i]; i++)
    {
        if (strlen(path) + strlen(exts[i]) + 1 < sizeof(candidate))
        {
            snprintf(candidate, sizeof(candidate), "%s%s", path, exts[i]);
            if (testpackfile(candidate, packfile) >= 0)
                return 1;
        }
    }
    return 0;
}

/* Reads a model file without loading it, to see whether it is type player. */
static int fb_model_file_is_player(const char *path)
{
    char *buf = NULL;
    size_t size = 0;
    char *line;
    int player = 0;

    if (!path || buffer_pakfile((char *)path, &buf, &size) != 1 || !buf)
        return 0;
    line = buf;
    while (line && *line)
    {
        char *next = strpbrk(line, "\r\n");
        char key[32], value[32];
        if (next)
        {
            *next++ = 0;
            while (*next == '\r' || *next == '\n') next++;
        }
        if (sscanf(line, "%31s %31s", key, value) == 2 &&
            !stricmp(key, "type") && !stricmp(value, "player"))
            player = 1;
        line = next;
    }
    free(buf);
    return player;
}

static int fb_is_sprite_command(const char *key)
{
    return !stricmp(key, "frame") || !stricmp(key, "icon") ||
           !stricmp(key, "iconpain") || !stricmp(key, "icondie") ||
           !stricmp(key, "iconget") || !stricmp(key, "iconw") ||
           !stricmp(key, "iconmphigh") || !stricmp(key, "iconmphalf") ||
           !stricmp(key, "iconmplow") || !stricmp(key, "iconmpmax") ||
           !stricmp(key, "iconmpnone") || !stricmp(key, "parrow") ||
           !stricmp(key, "parrow2") || !stricmp(key, "parrow3") ||
           !stricmp(key, "parrow4") || !stricmp(key, "alphamask");
}

/* Checks the sprite/palette assets a model file references before loading it.
 * load_cached_model() treats a missing sprite as fatal (borShutdown), so hidden
 * or on-demand models are checked first and skipped instead of exiting. */
static int fb_model_file_assets_ok(const char *path)
{
    char *buf = NULL;
    size_t size = 0;
    char *line;
    int ok = 1;
    static char last_path[512];
    static char last_missing[512];
    static int last_ok = 1;

    fb_missing_asset[0] = 0;
    if (!path || !path[0])
        return 1;
    if (!stricmp(path, last_path))
    {
        if (!last_ok)
            snprintf(fb_missing_asset, sizeof(fb_missing_asset), "%s", last_missing);
        return last_ok;
    }
    snprintf(last_path, sizeof(last_path), "%s", path);
    last_ok = 0;

    if (buffer_pakfile((char *)path, &buf, &size) != 1 || !buf)
        return 0;
    line = buf;
    while (line && *line)
    {
        char *next = strpbrk(line, "\r\n");
        char key[48], v1[512], v2[512];
        if (next)
        {
            *next++ = 0;
            while (*next == '\r' || *next == '\n') next++;
        }
        v2[0] = 0;
        if (sscanf(line, "%47s %511s %511s", key, v1, v2) >= 2)
        {
            char *hash = strchr(v1, '#');
            char *hash2 = strchr(v2, '#');
            if (hash) *hash = 0;
            if (hash2) *hash2 = 0;
            if (v1[0] == '"')
                memmove(v1, v1 + 1, strlen(v1));
            if (v2[0] == '"')
                memmove(v2, v2 + 1, strlen(v2));
            {
                size_t l = strlen(v1);
                while (l > 0 && (v1[l - 1] == '"' || isspace((unsigned char)v1[l - 1])))
                    v1[--l] = 0;
                l = strlen(v2);
                while (l > 0 && (v2[l - 1] == '"' || isspace((unsigned char)v2[l - 1])))
                    v2[--l] = 0;
            }
            if (!stricmp(key, "alternatepal"))
            {
                /* Missing alternate palettes are tolerated by the engine
                 * (palette skipped with a warning), so do not block
                 * unlock/start-as pre-checks for them. */
            }
            else if (fb_is_sprite_command(key) || !stricmp(key, "palette"))
            {
                if (v1[0] && stricmp(v1, "none") && !fb_pak_file_exists(v1))
                {
                    snprintf(fb_missing_asset, sizeof(fb_missing_asset), "%s", v1);
                    ok = 0;
                    break;
                }
            }
            else if (!stricmp(key, "remap"))
            {
                if (v1[0] && stricmp(v1, "none") && !fb_pak_file_exists(v1))
                {
                    snprintf(fb_missing_asset, sizeof(fb_missing_asset), "%s", v1);
                    ok = 0;
                    break;
                }
                if (v2[0] && stricmp(v2, "none") && !fb_pak_file_exists(v2))
                {
                    snprintf(fb_missing_asset, sizeof(fb_missing_asset), "%s", v2);
                    ok = 0;
                    break;
                }
            }
        }
        line = next;
    }
    free(buf);
    last_ok = ok;
    snprintf(last_missing, sizeof(last_missing), "%s", ok ? "" : fb_missing_asset);
    return ok;
}

static int fb_model_has_idle(s_model *m)
{
    return m && m->animation && m->animation[ANI_IDLE] && m->animation[ANI_IDLE]->numframes > 0;
}

/* The LNS fork (FB_LNS) has its own cache peek and load_cached_model(). */
#ifdef FB_LNS
/* its cache does not record the model type, so read the model file */
#define FB_PEEKED_PLAYER(i) (model_cache[i].path && \
    fb_ci_contains(model_cache[i].path, "chars") && \
    fb_model_file_is_player(model_cache[i].path) && \
    fb_model_file_assets_ok(model_cache[i].path))
#define FB_PEEKED_SECRET(i) 0
#define FB_LOAD_MODEL(name, owner) load_cached_model((name), (owner), 3, false)
#else
#define FB_PEEKED_PLAYER(i) (model_cache[i].peeked_player)
#define FB_PEEKED_SECRET(i) (model_cache[i].peeked_secret)
#define FB_LOAD_MODEL(name, owner) load_cached_model((name), (owner), 1)
#endif

#if OB_ENGINE_NUM == 6330
static int fb_engine_is_deferred(void)
{
#ifdef FB_LNS
    return 1;   /* the LNS engine always loads players when they are chosen */
#endif
    return fb_compat_profile == OB_PROFILE_FFLNS || ob_profile_for_path(packfile) == OB_PROFILE_FFLNS;
}

static int fb_cache_entry_is_player(unsigned int i)
{
    if (!model_cache || i >= models_cached)
        return 0;
    if (model_cache[i].model)
        return model_cache[i].model->type == TYPE_PLAYER;
    return fb_engine_is_deferred() && FB_PEEKED_PLAYER(i);
}

static int fb_cache_entry_is_secret(unsigned int i)
{
    if (!model_cache || i >= models_cached)
        return 0;
    if (model_cache[i].model)
        return model_cache[i].model->secret;
    return fb_engine_is_deferred() && FB_PEEKED_SECRET(i);
}

static const char *fb_cache_entry_name(unsigned int i)
{
    if (!model_cache || i >= models_cached)
        return "";
    if (model_cache[i].model && model_cache[i].model->name)
        return model_cache[i].model->name;
    return model_cache[i].name ? model_cache[i].name : "";
}
#else
static int fb_engine_is_deferred(void)
{
    return 0;
}

static int fb_cache_entry_is_player(unsigned int i)
{
    return model_cache && i < models_cached && model_cache[i].model &&
           model_cache[i].model->type == TYPE_PLAYER;
}

static int fb_cache_entry_is_secret(unsigned int i)
{
    return model_cache && i < models_cached && model_cache[i].model &&
           model_cache[i].model->secret;
}

static const char *fb_cache_entry_name(unsigned int i)
{
    if (!model_cache || i >= models_cached)
        return "";
    if (model_cache[i].model && model_cache[i].model->name)
        return model_cache[i].model->name;
    return model_cache[i].name ? model_cache[i].name : "";
}
#endif

/* Cheap player check for periodic status writes: uses the type recorded by
 * _peek_model_name() instead of re-reading every model and its assets from a
 * large pak every 60 ticks (that took ~10 s per write on Final Fight LNS). */
static int fb_cache_entry_is_player_status(unsigned int i)
{
#if OB_ENGINE_NUM == 6330
    if (!model_cache || i >= models_cached)
        return 0;
    if (model_cache[i].model)
        return model_cache[i].model->type == TYPE_PLAYER;
#ifdef FB_LNS
    return model_cache[i].peeked_player;
#else
    return fb_engine_is_deferred() && model_cache[i].peeked_player;
#endif
#else
    return fb_cache_entry_is_player(i);
#endif
}

/* Finds the cache path for a loaded model, or NULL. */
static const char *fb_model_cache_path(s_model *m)
{
    unsigned int i;
    if (!m || !model_cache)
        return NULL;
    for (i = 0; i < models_cached; i++)
    {
        if (model_cache[i].model == m && model_cache[i].path)
            return model_cache[i].path;
    }
    for (i = 0; i < models_cached; i++)
    {
        if (model_cache[i].name && m->name &&
            fb_names_equal_relaxed(model_cache[i].name, m->name) && model_cache[i].path)
            return model_cache[i].path;
    }
    return NULL;
}

/* Loads a cached model only after its referenced assets were verified. */
static s_model *fb_load_cache_index(unsigned int index, const char *owner)
{
    s_model *m;
    if (!model_cache || index >= models_cached || !model_cache[index].path)
        return NULL;
    if (!fb_model_file_assets_ok(model_cache[index].path))
        return NULL;
    m = FB_LOAD_MODEL(model_cache[index].name, (char *)owner);
    if (!m)
        m = findmodel(model_cache[index].name);
    return m;
}

static int fb_blocked_lives[MAX_PLAYERS];
static int fb_blocked_health[MAX_PLAYERS];
static int fb_blocked_lives_reported[MAX_PLAYERS];
static int fb_blocked_health_reported[MAX_PLAYERS];
static int fb_high_lives[MAX_PLAYERS];
static int fb_high_credits[MAX_PLAYERS];
static int fb_high_credits_global;
static unsigned int fb_unlock_scanned;
static int fb_select_reported;

/* ------------------------------------------------------------------------ */
/* --unlock-secrets: unlock through the game's own save file.                */
/*                                                                          */
/* The engine shows a player model on the select screen when its clearcount */
/* ("secret F N" in the model file) is at most the sum of all mode clears in */
/* the .sav, and, if F is set, only inside a level set with ifcomplete > 0  */
/* (itself open after that many clears).  The Final Fight LNS games also    */
/* have scripts that add times_completed of the first five records.         */
/* Other games get a save only if a playable character is locked this way.  */

/* Highest sum the Final Fight LNS scripts ask for. */
#define FB_FFLNS_SCRIPT_CLEARS 13
#define FB_UNLOCK_SCRIPT_RECORDS 5

static int fb_unlock_reported;
static unsigned int fb_unlock_need;     /* clears this game's unlocks ask for */
static int fb_unlock_save_ok;   /* the .sav now holds what is needed */

/* Largest N of a "secret x N" line in a model file, 0 if none. */
#ifndef FB_LNS
static unsigned int fb_model_file_clearcount(const char *path)
{
    char *buf = NULL;
    size_t size = 0;
    char *line;
    unsigned int best = 0;

    if (!path || buffer_pakfile((char *)path, &buf, &size) != 1 || !buf)
        return 0;
    line = buf;
    while (line && *line)
    {
        char *next = strpbrk(line, "\r\n");
        char key[32];
        int flag = 0, count = 0;
        if (next)
        {
            *next++ = 0;
            while (*next == '\r' || *next == '\n') next++;
        }
        if (sscanf(line, "%31s %d %d", key, &flag, &count) == 3 &&
            !stricmp(key, "secret") && count > (int)best && count < 1000)
            best = (unsigned int)count;
        line = next;
    }
    free(buf);
    return best;
}
#endif

/* For games that are not LNS: a model file's last "type" and "secret" lines,
 * read the way the engine reads them.  1 if it is a player model. */
static int fb_model_file_lock(const char *path, int *secret, int *clears)
{
    char *buf = NULL;
    size_t size = 0;
    char *line;
    int player = 0;

    *secret = 0;
    *clears = 0;
    if (!path || buffer_pakfile((char *)path, &buf, &size) != 1 || !buf)
        return 0;
    line = buf;
    while (line && *line)
    {
        char *next = strpbrk(line, "\r\n");
        char key[32] = "", a[32] = "", b[32] = "";
        int got;
        if (next)
        {
            *next++ = 0;
            while (*next == '\r' || *next == '\n') next++;
        }
        got = sscanf(line, "%31s %31s %31s", key, a, b);
        if (got >= 2 && !stricmp(key, "type"))
            player = !stricmp(a, "player");
        else if (got >= 1 && !stricmp(key, "secret"))
        {
            *secret = atoi(a);
            *clears = atoi(b);
        }
        line = next;
    }
    free(buf);
    return player;
}

/* 0 if choosing this level set goes past the select screen. */
static int fb_set_has_select(const s_set_entry *set)
{
#if OB_ENGINE_NUM < 6330
    return !set->noselect && !set->skipselect[0];
#else
    return set->numlevels <= 0 || set->levelorder[0].type != LE_TYPE_SKIP_SELECT;
#endif
}

/* Clears to write for a game that is not LNS; 0 unless a playable character
 * that the game loads is locked by the clear count.  A mode that only opens
 * after a clear, or a locked enemy or boss, is not a reason to touch the save. */
static unsigned int fb_unlock_character_clears(void)
{
    unsigned int most = 0, gate = 0, i;
    int secret_player = 0, select_after_clear = 0;

    for (i = 0; model_cache && i < models_cached; i++)
    {
        int secret, clears;
        if (!model_cache[i].path ||
            !fb_model_file_lock(model_cache[i].path, &secret, &clears))
            continue;
        if (secret)
            secret_player = 1;
        if (clears > 0 && clears < 1000 && (unsigned int)clears > most)
            most = (unsigned int)clears;
    }
    for (i = 0; i < (unsigned int)num_difficulties; i++)
    {
        int n = (int)levelsets[i].ifcomplete;
        if (n <= 0 || n >= 1000)
            continue;
        if ((unsigned int)n > gate)
            gate = (unsigned int)n;
        if (fb_set_has_select(&levelsets[i]))
            select_after_clear = 1;
    }
    if (!most && !(secret_player && select_after_clear))
        return 0;
    return most > gate ? most : gate;
}

static unsigned int fb_unlock_required_clears(void)
{
    unsigned int need = fb_lns_game >= 2 ? FB_FFLNS_SCRIPT_CLEARS : 0;
    unsigned int i;

    for (i = 0; i < (unsigned int)num_difficulties; i++)
    {
        int n = (int)levelsets[i].ifcomplete;
        if (n > (int)need && n < 1000)
            need = (unsigned int)n;
    }
    for (i = 0; model_cache && i < models_cached; i++)
    {
        unsigned int n = 0;
#ifdef FB_LNS
        /* the LNS engine has read this from every model file already */
        if (model_cache[i].clearcount > 0 && model_cache[i].clearcount < 1000)
            n = (unsigned int)model_cache[i].clearcount;
#else
        if (model_cache[i].path && fb_ci_contains(model_cache[i].path, "chars"))
            n = fb_model_file_clearcount(model_cache[i].path);
#endif
        if (n > need)
            need = n;
    }
    return need;
}

/* Writes size bytes to a new file; 1 on success. */
static int fb_write_file(const char *path, const void *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f)
        return 0;
    ok = fwrite(data, 1, size, f) == size;
    if (fclose(f))
        ok = 0;
    if (!ok)
        fb_saves_remove(path);
    return ok;
}

/* First unused name of <path>.bak, <path>.bak2, ...; 0 if there is none. */
static int fb_backup_name(const char *path, char *out, size_t cap)
{
    int n;
    for (n = 1; n < 1000; n++)
    {
        FILE *f;
        if (n == 1)
            snprintf(out, cap, "%s.bak", path);
        else
            snprintf(out, cap, "%s.bak%d", path, n);
        f = fopen(out, "rb");
        if (!f)
            return 1;
        fclose(f);
    }
    return 0;
}

static void fb_unlock_save_report(const char *status, unsigned int need, const char *path)
{
    char escaped[1400];
    ob_json_escape(path, escaped, sizeof(escaped), OB_JSON_PLAIN);
    writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"unlock-save\",\"status\":\"%s\",\"clears\":%u,\"file\":\"%s\"}\n",
                   status, need, escaped);
    fprintf(stderr, "[RomsetBOR] unlock-secrets save: %s (%u clears) %s\n", status, need, path);
}

/* Raises record 0 until the records the game adds up reach `need`; 1 if it
 * had to.  Never lowers a count.  The engine adds up all records; the Final
 * Fight LNS scripts only the first five. */
static int fb_unlock_raise(s_savelevel *records, unsigned int need)
{
    unsigned int have = 0;
    size_t i;

    /* the engine only reads num_difficulties records */
    for (i = 0; i < (size_t)num_difficulties &&
                (!fb_lns_game || i < FB_UNLOCK_SCRIPT_RECORDS); i++)
    {
        unsigned int n = (unsigned int)records[i].times_completed;
        if (n >= need || have + n >= need)
            return 0;
        have += n;
    }
    records[0].times_completed += need - have;
    return 1;
}

/* Creates the game's .sav, or raises its clear count (never lowers it, keeps
 * everything else, backs the old file up first). */
void fb_unlock_save_apply(void)
{
    char path[MAX_BUFFER_LEN + 64] = {""};
    char name[MAX_BUFFER_LEN] = {""};
    char other[MAX_BUFFER_LEN + 96];
    const size_t rec = sizeof(*savelevel);
    unsigned char *old = NULL, *data = NULL;
    s_savelevel *records;
    size_t oldsize = 0, newsize, oldrecs = 0, nrec, i;
    unsigned int need;
    FILE *f;

    fb_unlock_save_ok = 0;
    fb_unlock_need = 0;
    if (!fb_unlock_secrets || !savelevel || num_difficulties <= 0)
        return;
    need = fb_unlock_need = fb_lns_game ? fb_unlock_required_clears()
                                        : fb_unlock_character_clears();
    /* capture runs write nothing: fb_unlock_secrets_apply raises memory only */
    if (!need || fb_capture_mode)
        return;
    getBasePath(path, "Saves", 0);
    getPakName(name, 0);
    if (strlen(path) + strlen(name) >= MAX_BUFFER_LEN)
        return;
    strcat(path, name);

    f = fopen(path, "rb");
    if (f)
    {
        long len = -1;
        if (!fseek(f, 0, SEEK_END))
            len = ftell(f);
        /* only a whole number of this engine's records can be edited safely */
        if (len < 0 || (size_t)len % rec || (size_t)len > 256 * rec || fseek(f, 0, SEEK_SET))
        {
            fclose(f);
            fb_unlock_save_report("left_unchanged_unknown_format", need, path);
            return;
        }
        oldsize = (size_t)len;
        if (oldsize)
        {
            old = (unsigned char *)malloc(oldsize);
            if (!old || fread(old, 1, oldsize, f) != oldsize)
            {
                fclose(f);
                free(old);
                fb_unlock_save_report("failed_read", need, path);
                return;
            }
        }
        fclose(f);
        oldrecs = oldsize / rec;
        /* the engine would not read a save of another version */
        if (oldsize && ((const s_savelevel *)old)->compatibleversion != CV_SAVED_GAME)
        {
            free(old);
            fb_unlock_save_report("left_unchanged_unknown_format", need, path);
            return;
        }
    }

    nrec = oldrecs > (size_t)num_difficulties ? oldrecs : (size_t)num_difficulties;
    newsize = nrec * rec;
    data = (unsigned char *)calloc(nrec, rec);
    if (!data)
    {
        free(old);
        fb_unlock_save_report("failed_memory", need, path);
        return;
    }
    if (oldsize)
        memcpy(data, old, oldsize);
    records = (s_savelevel *)data;
    for (i = oldrecs; i < nrec; i++)
    {
        records[i].compatibleversion = CV_SAVED_GAME;
        if (i < (size_t)num_difficulties && levelsets[i].name)
            strncpy(records[i].dName, levelsets[i].name, MAX_NAME_LEN - 1);
    }
    if (!fb_unlock_raise(records, need))
    {
        fb_unlock_save_ok = 1;
        fb_unlock_save_report("already_unlocked", need, path);
    }
    else
    {
        snprintf(other, sizeof(other), "%s.new", path);
        if (!fb_write_file(other, data, newsize))
            fb_unlock_save_report("failed_write", need, path);
        else
        {
            char backup[MAX_BUFFER_LEN + 96];
            if (oldsize && (!fb_backup_name(path, backup, sizeof(backup)) ||
                            !fb_write_file(backup, old, oldsize)))
            {
                fb_saves_remove(other);
                fb_unlock_save_report("failed_backup", need, path);
            }
            else
            {
                /* Windows rename() does not replace an existing file, and the old
                 * save must survive a failed rename: move it aside first, then
                 * put it back if the new file cannot be renamed into place. */
                char oldtmp[MAX_BUFFER_LEN + 96];
                int moved;
                snprintf(oldtmp, sizeof(oldtmp), "%s.old", path);
                fb_saves_remove(oldtmp);
                moved = fb_saves_rename(path, oldtmp) == 0;
                if (fb_saves_rename(other, path))
                {
                    if (moved)
                        fb_saves_rename(oldtmp, path);
                    fb_saves_remove(other);
                    fb_unlock_save_report("failed_rename", need, path);
                }
                else
                {
                    if (moved)
                        fb_saves_remove(oldtmp);
                    fb_unlock_save_ok = 1;
                    fb_unlock_save_report(oldsize ? "updated" : "created", need, path);
                }
            }
        }
    }
    free(data);
    free(old);
    if (fb_unlock_save_ok)
        loadGameFile();         /* the title screen and scripts see it now */
}

/* Make every playable model selectable, including models flagged secret and
 * models the select file did not list. Only TYPE_PLAYER models are touched. */
void fb_unlock_secrets_apply(void)
{
    unsigned int i;

    if (!fb_unlock_secrets)
        return;
    /* capture runs: the game's scripts read the clears from here; nothing is
     * saved, and a loadGameFile() is followed by another raise */
    if (fb_capture_mode && fb_unlock_need && savelevel && num_difficulties > 0)
        fb_unlock_raise(savelevel, fb_unlock_need);
#if OB_ENGINE_NUM == 6330
    /* Deferred LNS rosters: reading every model file here each frame stopped
     * these games from getting going.  The save written at start unlocks them
     * the way the game intends; without it (capture runs write nothing) raise
     * the in-memory clear count only. */
    if (fb_lns_game && fb_engine_is_deferred())
    {
        if (!fb_unlock_save_ok)
            bonus = 999;
        if (!fb_unlock_reported)
        {
            fb_unlock_reported = 1;
            writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"unlock-secrets\",\"status\":\"ok\"}\n");
        }
        return;
    }
#endif
    allow_secret_chars = 1;
    bonus = 999;
    if (!model_cache)
        return;
    /* "know" models are not loaded until used. models.txt is parsed in pieces,
     * so scan again whenever the cache grows; a one-shot flag could run before
     * the hidden `know` entries were added and then never retry. */
    if (models_cached != fb_unlock_scanned)
    {
        fb_unlock_scanned = models_cached;
        for (i = 0; i < models_cached; i++)
        {
            /* FFLNS/6330 keeps its large roster unparsed until the select
             * screen or spawn asks for a model; the cache peek already knows
             * the type/secret, so only mark the cache entry (never load it). */
#if OB_ENGINE_NUM == 6330
            if (fb_engine_is_deferred())
            {
                if (!model_cache[i].model && FB_PEEKED_PLAYER(i))
                    model_cache[i].selectable = 1;
                continue;
            }
#endif
            if (!model_cache[i].model && model_cache[i].path &&
                fb_ci_contains(model_cache[i].path, "chars") &&
                fb_model_file_is_player(model_cache[i].path))
            {
                if (!fb_model_file_assets_ok(model_cache[i].path))
                {
                    char escaped[1024];
                    ob_json_escape(fb_cache_entry_name(i), escaped, sizeof(escaped), OB_JSON_PLAIN);
                    writeToLogFile("unlock-secrets: skipping model '%s' (path '%s'): missing asset '%s'\n",
                                   model_cache[i].name ? model_cache[i].name : "",
                                   model_cache[i].path,
                                   fb_missing_asset[0] ? fb_missing_asset : "?");
                    writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"unlock-secrets\",\"status\":\"skip_missing_assets\",\"model\":\"%s\"}\n",
                                   escaped);
                    model_cache[i].selectable = 0;
                    continue;
                }
                FB_LOAD_MODEL(model_cache[i].name, "unlock-secrets");
            }
        }
    }
    for (i = 0; i < models_cached; i++)
    {
        if (fb_cache_entry_is_player(i))
            model_cache[i].selectable = 1;
    }
    {
        int count = 0;
        char names[8192];
        size_t used = 0;
        names[0] = 0;
        for (i = 0; i < models_cached; i++)
        {
            if (fb_cache_entry_is_player(i))
            {
                const char *n = fb_cache_entry_name(i);
                char escaped[1024];
                ob_json_escape(n, escaped, sizeof(escaped), OB_JSON_PLAIN);
                count++;
                if (used + strlen(escaped) + 4 < sizeof(names))
                {
                    used += (size_t) snprintf(names + used, sizeof(names) - used, "%s\"%s\"", count > 1 ? "," : "", escaped);
                }
            }
        }
        if (count != fb_select_reported)
        {
            fb_select_reported = count;
            writeToLogFile("ROMBOR_SELECT_JSON {\"count\":%d,\"names\":[%s]}\n", count, names);
        }
    }
    if (!fb_unlock_reported)
    {
        fb_unlock_reported = 1;
        writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"unlock-secrets\",\"status\":\"ok\"}\n");
    }
}

static unsigned int fb_random_seed(void)
{
    const char *env = getenv("ROMBOR_START_AS_SEED");
    unsigned int s;
    if (env && *env)
    {
        s = (unsigned int)strtoul(env, NULL, 0);
        if (s)
            return s;
    }
    s = (unsigned int)fb_getpid() * 2654435761u;
    s ^= ((unsigned int)(size_t)&s >> 4) ^ ((unsigned int)(size_t)&model_cache >> 4);
    s ^= (unsigned int)(size_t)model_cache;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    if (!s)
        s = 0x9e3779b9u;
    return s;
}

static unsigned int fb_random_next(unsigned int *state)
{
    unsigned int x = *state;
    if (!x)
        x = 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static int fb_random_candidate(unsigned int i)
{
    const char *name;
    if (!model_cache || i >= models_cached)
        return 0;
    name = fb_cache_entry_name(i);
    if (!name || !name[0] || fb_names_equal_ci(name, "random"))
        return 0;
    if (model_cache[i].model)
        return model_cache[i].model->type == TYPE_PLAYER;
#if OB_ENGINE_NUM == 6330
    if (fb_engine_is_deferred())
        return FB_PEEKED_PLAYER(i);
#endif
    if (!model_cache[i].path || !fb_ci_contains(model_cache[i].path, "chars"))
        return 0;
    return fb_model_file_is_player(model_cache[i].path);
}

/* --start-as: write the requested model into skipselect[0] so selectplayer()
 * returns immediately. Returns 1 when the model exists, is a clean playable
 * player model and is safe to spawn. */
int fb_start_as_prepare(char *skip0, int skip_size)
{
    s_model *m = NULL;
    char request[64];
    char escaped[1024];
    const char *path;
    int index = -1;
    int relaxed = -1;
    unsigned int i;
    int is_random = 0;
    int cand_count = 0;
    int *cand = NULL;
    unsigned int rng;
    unsigned int seed = 0;

    if (!fb_start_as[0] || !skip0 || skip_size <= 1)
        return 0;
    snprintf(request, sizeof(request), "%s", fb_start_as);
    {
        char *p = request;
        while (*p && isspace((unsigned char)*p)) p++;
        if (p != request) memmove(request, p, strlen(p) + 1);
        {
            size_t l = strlen(request);
            while (l > 0 && isspace((unsigned char)request[l - 1])) request[--l] = 0;
        }
    }
    is_random = fb_names_equal_ci(request, "random");
    if (is_random && model_cache && models_cached > 0)
    {
        cand = (int *)malloc(sizeof(int) * (size_t)models_cached);
        if (!cand)
        {
            writeToLogFile("start-as random: out of memory choosing a player\n");
            fb_start_as[0] = 0;
            return 0;
        }
        for (i = 0; i < models_cached; i++)
        {
            if (fb_random_candidate(i))
                cand[cand_count++] = (int)i;
        }
        if (cand_count > 0)
        {
            int k;
            seed = fb_random_seed();
            rng = seed;
            for (i = (unsigned int)cand_count; i > 1; i--)
            {
                unsigned int j = fb_random_next(&rng) % i;
                int tmp = cand[i - 1];
                cand[i - 1] = cand[j];
                cand[j] = tmp;
            }
            writeToLogFile("start-as random: seed %u, %d candidate(s)\n", seed, cand_count);
            for (k = 0; k < cand_count; k++)
            {
                int ci = cand[k];
                s_model *cm = model_cache[ci].model;
                const char *cname;
                if (!cm)
                    cm = fb_load_cache_index((unsigned int)ci, "start-as");
                if (!cm || cm->type != TYPE_PLAYER || !fb_model_has_idle(cm))
                    continue;
                cname = cm->name;
                if (!cname)
                    continue;
                strncpy(skip0, cname, (size_t)skip_size - 1);
                skip0[skip_size - 1] = 0;
                snprintf(fb_start_as, sizeof(fb_start_as), "%s", cname);
                ob_json_escape(skip0, escaped, sizeof(escaped), OB_JSON_PLAIN);
                writeToLogFile("start-as random: seed %u chose '%s'\n", seed, cname);
                writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"ok\",\"character\":\"%s\",\"random\":true,\"seed\":%u}\n", escaped, seed);
                free(cand);
                return 1;
            }
            writeToLogFile("start-as random: no usable selectable player among %d candidate(s) (seed %u)\n", cand_count, seed);
            ob_json_escape(request, escaped, sizeof(escaped), OB_JSON_PLAIN);
            writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"not_found\",\"character\":\"%s\"}\n", escaped);
            free(cand);
            fb_start_as[0] = 0;
            return 0;
        }
        free(cand);
        cand = NULL;
    }
    m = findmodel(request);
    if (!m && model_cache)
    {
        for (i = 0; i < models_cached; i++)
        {
            const char *cname = model_cache[i].model && model_cache[i].model->name
                              ? model_cache[i].model->name : model_cache[i].name;
            if (!cname)
                continue;
            if (fb_names_equal_ci(cname, request))
            {
                index = (int)i;
                break;
            }
            if (relaxed < 0 && fb_names_equal_relaxed(cname, request))
                relaxed = (int)i;
        }
        if (index < 0)
            index = relaxed;
        if (index >= 0)
        {
            if (model_cache[index].model)
                m = model_cache[index].model;
            else
                m = fb_load_cache_index((unsigned int)index, "start-as");
            if (!m)
            {
                ob_json_escape(request, escaped, sizeof(escaped), OB_JSON_PLAIN);
                writeToLogFile("start-as character '%s' is not a loadable model%s%s%s\n",
                               request,
                               fb_missing_asset[0] ? " (missing asset: " : "",
                               fb_missing_asset[0] ? fb_missing_asset : "",
                               fb_missing_asset[0] ? ")" : "");
                writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"%s\",\"character\":\"%s\"}\n",
                               fb_missing_asset[0] ? "missing_assets" : "not_found", escaped);
                if (index >= 0 && index < (int)models_cached)
                    model_cache[index].selectable = 0;
                fb_start_as[0] = 0;
                return 0;
            }
        }
    }
    if (!m && model_cache)
    {
        /* Last fallback: a loaded model matching the quote-cleaned name. */
        for (i = 0; i < models_cached; i++)
        {
            if (model_cache[i].model && fb_names_equal_relaxed(model_cache[i].model->name, request))
            {
                m = model_cache[i].model;
                break;
            }
        }
    }
    if (!m || m->type != TYPE_PLAYER)
    {
        ob_json_escape(request, escaped, sizeof(escaped), OB_JSON_PLAIN);
        writeToLogFile("start-as character '%s' is not a playable model\n", request);
        writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"not_found\",\"character\":\"%s\"}\n", escaped);
        fb_start_as[0] = 0;
        return 0;
    }
    if (!fb_model_has_idle(m))
    {
        ob_json_escape(m->name ? m->name : request, escaped, sizeof(escaped), OB_JSON_PLAIN);
        writeToLogFile("start-as character '%s' has no idle animation; refusing to spawn broken model\n",
                       m->name ? m->name : request);
        writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"unplayable\",\"character\":\"%s\"}\n", escaped);
        fb_start_as[0] = 0;
        return 0;
    }
    path = fb_model_cache_path(m);
    if (path && !fb_model_file_assets_ok(path))
    {
        ob_json_escape(m->name ? m->name : request, escaped, sizeof(escaped), OB_JSON_PLAIN);
        writeToLogFile("start-as character '%s' references missing asset '%s'; refusing to spawn\n",
                       m->name ? m->name : request, fb_missing_asset);
        writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"missing_assets\",\"character\":\"%s\"}\n", escaped);
        fb_start_as[0] = 0;
        return 0;
    }
    if (!m->name)
    {
        fb_start_as[0] = 0;
        return 0;
    }
    strncpy(skip0, m->name, (size_t)skip_size - 1);
    skip0[skip_size - 1] = 0;
    ob_json_escape(skip0, escaped, sizeof(escaped), OB_JSON_PLAIN);
    writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"start-as\",\"status\":\"ok\",\"character\":\"%s\"}\n", escaped);
    return 1;
}

static int fb_player_health(entity *e)
{
#if OB_ENGINE_NUM == 6391 || OB_ENGINE_NUM == 6330
    return e->energy_status.health_current;
#elif OB_ENGINE_NUM >= 7555
    return e->energy_state.health_current;
#else
    return e->health;
#endif
}

static int fb_player_max_health(entity *e)
{
    return e->modeldata.health;
}

static int fb_player_ammo(entity *e)
{
    if (!e || !e->exists || !e->weapent)
        return 0;
#if OB_ENGINE_NUM >= 7555
    return (int)e->weapent->modeldata.weapon_properties.use_count;
#else
    return (int)e->weapent->modeldata.shootnum;
#endif
}

/* --cheat-ammo / cheat_ammo=on, or the engine's own in-game cheat menu. */
static int fb_ammo_cheat_enabled(void)
{
#if OB_ENGINE_NUM >= 7555
    return fb_cheat_ammo || (global_config.cheats & CHEAT_OPTIONS_AMMO_ACTIVE);
#else
    return fb_cheat_ammo || ammocheat;
#endif
}

static int fb_player_mp(entity *e)
{
    if (!e || !e->exists)
        return 0;
#if OB_ENGINE_NUM <= 4153
    return (int)e->mp;
#elif OB_ENGINE_NUM == 6330 || OB_ENGINE_NUM == 6391
    return (int)e->energy_status.mp_current;
#else
    return (int)e->energy_state.mp_current;
#endif
}

static int fb_player_max_mp(entity *e)
{
    if (!e || !e->exists)
        return 0;
    return (int)e->modeldata.mp;
}

static void fb_set_player_mp(entity *e, int value, int set_display)
{
    if (!e || !e->exists)
        return;
#if OB_ENGINE_NUM <= 4153
    e->mp = value;
    if (set_display)
        e->oldmp = value;
#elif OB_ENGINE_NUM == 6330 || OB_ENGINE_NUM == 6391
    e->energy_status.mp_current = value;
    if (set_display)
        e->energy_status.mp_old = value;
#else
    e->energy_state.mp_current = value;
    if (set_display)
        e->energy_state.mp_old = value;
#endif
}

/* --cheat-special / the F1 "Infinite special gauge" toggle, or the in-game
 * Infinite Energy option on engines that have one. */
static int fb_special_cheat_enabled(void)
{
#if OB_ENGINE_NUM >= 7555
    return fb_cheat_special || (global_config.cheats & CHEAT_OPTIONS_ENERGY_ACTIVE);
#else
    return fb_cheat_special;
#endif
}

/* Keeps the player's engine MP (special/energy gauge) at its model maximum.
 * AvP and other OpenBOR games store the gauge in entity MP and spend it with
 * animation energycost/mponly or changeentityproperty(e,"mp",...); restoring
 * it before each entity update also covers script reads of that property. */
static void fb_special_gauge_apply(void)
{
    int p;

    if (!fb_cheat_special)
        return;
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        entity *e = player[p].ent;
        int max;
        if (!e || !e->exists || !(e->modeldata.type & TYPE_PLAYER))
            continue;
        max = fb_player_max_mp(e);
        if (max <= 0)
            continue;
        fb_set_player_mp(e, max, 1);
    }
}

static void fb_set_player_health(entity *e, int value)
{
#if OB_ENGINE_NUM == 6391 || OB_ENGINE_NUM == 6330
    e->energy_status.health_current = value;
#elif OB_ENGINE_NUM >= 7555
    e->energy_state.health_current = value;
#else
    e->health = value;
#endif
}

static void fb_set_enemy_one_hit(entity *e)
{
    if (!e || !e->exists)
        return;
    if ((e->modeldata.type & TYPE_ENEMY) && !(e->modeldata.type & TYPE_PLAYER))
    {
        if (fb_player_health(e) > 1)
            fb_set_player_health(e, 1);
    }
}

static int fb_weapon_sel[MAX_PLAYERS];
static int fb_weapon_fail[MAX_PLAYERS];  /* refused re-equips in a row */
static s_model *fb_weapon_base[MAX_PLAYERS];
static s_level *fb_weapon_level[MAX_PLAYERS];
static char fb_weapon_level_name[MAX_PLAYERS][256];
static int fb_weapon_level_idx[MAX_PLAYERS];
static entity *fb_weapon_ent[MAX_PLAYERS];
static int fb_weapon_pending[MAX_PLAYERS];
static int fb_weapon_pending_sel[MAX_PLAYERS];
static char fb_weapon_sel_item[MAX_PLAYERS][80];
static int fb_weapon_sel_windex[MAX_PLAYERS];

/* ------------------------------------------------------------------------ */
/* Give weapon: the game's weapon item models plus the character's weapon    */
/* list.                                                                     */
/*                                                                           */
/* Weapon pickups are ITEM models (type item, subtype weapon, weapnum N).    */
/* The engine applies one through didfind_item(), which drops the old weapon,*/
/* sets weapent, switches the model through set_weapon(slot) and preserves   */
/* ammo / limited-use state.  Give weapon now spawns the real item at the    */
/* player, runs the engine's item pickup script and didfind_item(), so the    */
/* result is the same as touching that item in the level.  A token ID is used*/
/* by the host API instead of a plain list slot: item tokens are cache index  */
/* + 1, and (only for games with no usable weapon item models at all) list   */
/* form tokens are FB_WEAPON_FALLBACK_BIT | slot.                            */

#define FB_WEAPON_FALLBACK_BIT 0x40000000
#define FB_WEAPON_ITEM_TOKEN(i) ((int)(i) + 1)

typedef struct
{
    unsigned char probed;       /* 0 unknown, 1 done */
    unsigned char is_item;      /* type item + subtype weapon + usable */
    unsigned char load_checked; /* 0 unknown, 1 ok, 2 bad */
    unsigned char form_checked; /* target weapon-form check done */
    unsigned char form_ok;      /* target has an attack animation with frames */
    int weapon_index;
    char name[80];
} fb_weapon_probe_t;

static fb_weapon_probe_t *fb_wprobe;
static unsigned int fb_wprobe_count;
static int fb_weapon_scan_done;
static int fb_weapon_has_items;
static const void *fb_wcache_ptr;
static unsigned int fb_wcache_count;
static char fb_wcache_first[192];
static char fb_wcache_last[192];

static void fb_weapon_clear(int p)
{
    if (p < 0 || p >= MAX_PLAYERS)
        return;
    fb_weapon_sel[p] = 0;
    fb_weapon_base[p] = NULL;
    fb_weapon_level[p] = NULL;
    fb_weapon_level_name[p][0] = 0;
    fb_weapon_level_idx[p] = 0;
    fb_weapon_ent[p] = NULL;
    fb_weapon_pending[p] = 0;
    fb_weapon_pending_sel[p] = 0;
    fb_weapon_sel_item[p][0] = 0;
    fb_weapon_sel_windex[p] = 0;
}

static void fb_weapon_reset_all(void)
{
    int p;
    for (p = 0; p < MAX_PLAYERS; p++)
        fb_weapon_clear(p);
    if (fb_wprobe)
        free(fb_wprobe);
    fb_wprobe = NULL;
    fb_wprobe_count = 0;
    fb_weapon_scan_done = 0;
    fb_weapon_has_items = 0;
    fb_wcache_ptr = NULL;
    fb_wcache_count = 0;
    fb_wcache_first[0] = 0;
    fb_wcache_last[0] = 0;
}

static void fb_weapon_cache_describe(int which, char *out, size_t cap)
{
    const char *name = "";
    const char *path = "";
    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (!model_cache || models_cached == 0)
        return;
    if (which == 0)
    {
        name = model_cache[0].name ? model_cache[0].name : "";
        path = model_cache[0].path ? model_cache[0].path : "";
    }
    else
    {
        unsigned int last = (unsigned int)(models_cached - 1);
        name = model_cache[last].name ? model_cache[last].name : "";
        path = model_cache[last].path ? model_cache[last].path : "";
    }
    snprintf(out, cap, "%s|%s", name, path);
}

/* Detects a new game/model cache and drops stale probe data and selections. */
static int fb_weapon_sync_cache(void)
{
    char first[192], last[192];
    if (!model_cache || models_cached == 0)
    {
        if (fb_wcache_ptr || fb_wcache_count || fb_wprobe)
            fb_weapon_reset_all();
        return 0;
    }
    fb_weapon_cache_describe(0, first, sizeof(first));
    fb_weapon_cache_describe(1, last, sizeof(last));
    if (fb_wcache_ptr != (const void *)model_cache ||
        fb_wcache_count != (unsigned int)models_cached ||
        strcmp(fb_wcache_first, first) != 0 ||
        strcmp(fb_wcache_last, last) != 0)
    {
        fb_weapon_reset_all();
        fb_wcache_ptr = model_cache;
        fb_wcache_count = (unsigned int)models_cached;
        snprintf(fb_wcache_first, sizeof(fb_wcache_first), "%s", first);
        snprintf(fb_wcache_last, sizeof(fb_wcache_last), "%s", last);
    }
    if (!fb_wprobe)
    {
        fb_wprobe = (fb_weapon_probe_t *)calloc((size_t)models_cached, sizeof(*fb_wprobe));
        if (!fb_wprobe)
            return 0;
        fb_wprobe_count = (unsigned int)models_cached;
    }
    return 1;
}

static int fb_model_weapon_count(const s_model *m)
{
    int count;
    if (!m)
        return 0;
#if OB_ENGINE_NUM >= 7555
    count = m->weapon_properties.weapon_count;
#else
    count = m->numweapons;
#endif
    if (count < 0)
        return 0;
    if (count > 256)
        count = 256;
    return count;
}

/* Returns the model cache index for a 1-based weapon slot, or -1.  Engine
 * set_weapon only accepts a non-zero model index (0/-1 resets the model). */
static int fb_model_weapon_index(const s_model *m, int slot)
{
    int idx;
    if (!m || slot <= 0 || slot > fb_model_weapon_count(m))
        return -1;
#if OB_ENGINE_NUM >= 7555
    if (!m->weapon_properties.weapon_list)
        return -1;
    idx = m->weapon_properties.weapon_list[slot - 1];
#else
    if (!m->weapon)
        return -1;
    idx = m->weapon[slot - 1];
#endif
    if (idx <= 0)
        return -1;
#if OB_ENGINE_NUM == 8025
    if ((uint64_t)idx >= models_cached)
        return -1;
#else
    if ((unsigned int)idx >= models_cached)
        return -1;
#endif
    return idx;
}

static const char *fb_weapon_index_name(int idx)
{
    const char *name = NULL;
    if (!model_cache || idx <= 0)
        return "";
#if OB_ENGINE_NUM == 8025
    if ((uint64_t)idx >= models_cached)
        return "";
#else
    if ((unsigned int)idx >= models_cached)
        return "";
#endif
    if (model_cache[idx].model && model_cache[idx].model->name)
        name = model_cache[idx].model->name;
    if ((!name || !name[0]) && model_cache[idx].name)
        name = model_cache[idx].name;
    return name ? name : "";
}

static entity *fb_weapon_player(int port)
{
    entity *e;
    if (port < 0 || port >= MAX_PLAYERS)
        return NULL;
    e = player[port].ent;
    if (!e || !e->exists || !(e->modeldata.type & TYPE_PLAYER))
        return NULL;
    return e;
}

static s_model *fb_weapon_base_model(entity *e)
{
    if (!e)
        return NULL;
    return e->defaultmodel ? e->defaultmodel : e->model;
}

static int fb_weapon_model_loadable(int idx)
{
    fb_weapon_probe_t *p;
    if (!fb_weapon_sync_cache() || idx <= 0 ||
        (unsigned int)idx >= (unsigned int)models_cached)
        return 0;
    if (model_cache[idx].model)
        return 1;
    p = &fb_wprobe[idx];
    if (!p->load_checked)
    {
        const char *path = model_cache[idx].path;
        p->load_checked = (path && path[0] && fb_model_file_assets_ok(path)) ? 1 : 2;
    }
    return p->load_checked == 1;
}

/* True when a weapon slot points back at the character's default form.  The
 * engine's set_model_ex() ignores a switch to the model already worn, so such
 * a slot can never visibly show the weapon (e.g. BK Vacuum Shiva, T.Bird
 * Billy/Jimmy). */
static int fb_weapon_target_is_base(const s_model *base, int idx)
{
    if (!base || !model_cache || idx <= 0 ||
        (unsigned int)idx >= (unsigned int)models_cached)
        return 1;
    if (base->index == idx)
        return 1;
    if (model_cache[idx].model && model_cache[idx].model == base)
        return 1;
    if (base->path && model_cache[idx].path &&
        !strcmp(base->path, model_cache[idx].path))
        return 1;
    return 0;
}

/* Reads a model file without loading it.  Non-weapon alternate forms (bikes,
 * planes, etc. in Battletoads Return Of The Dark Forces) declare empty
 * attack placeholders (anim attack with no frame), and switching to one either
 * shows no weapon or crashes older engines in ent_set_model().  Reject a model
 * whose attack blocks are all empty stubs, but keep minimal/synthetic weapon
 * forms that simply omit attack animations. */
static int fb_model_file_has_attack(const char *path)
{
    char *buf = NULL;
    size_t size = 0;
    char *p;
    int in_script = 0, in_attack = 0, has_frame = 0, empty_attack = 0;

    if (!path || !path[0] ||
        buffer_pakfile((char *)path, &buf, &size) != 1 || !buf)
        return 1;
    p = buf;
    while (p && *p)
    {
        char *line = p;
        char *nl = strpbrk(p, "\r\n");
        char *s, *key, *an;
        if (nl)
        {
            *nl = 0;
            p = nl + 1;
            while (*p == '\r' || *p == '\n')
                p++;
        }
        else
            p = NULL;
        s = line;
        while (*s && isspace((unsigned char)*s))
            s++;
        if (!*s || *s == '#')
            continue;
        if (in_script)
        {
            if (strstr(s, "end_script"))
                in_script = 0;
            continue;
        }
        if (!strncmp(s, "@script", 7))
        {
            if (!strstr(s, "end_script"))
                in_script = 1;
            continue;
        }
        key = s;
        while (*s && !isspace((unsigned char)*s))
            s++;
        if (*s)
            *s++ = 0;
        while (*s && isspace((unsigned char)*s))
            s++;
        if (fb_names_equal_ci(key, "anim") ||
            fb_names_equal_ci(key, "animation"))
        {
            if (in_attack)
                empty_attack = 1;
            an = s;
            while (*s && !isspace((unsigned char)*s))
                s++;
            if (*s)
                *s = 0;
            in_attack = fb_ci_contains(an, "attack");
            continue;
        }
        if (in_attack && fb_names_equal_ci(key, "frame") &&
            *s && !fb_names_equal_ci(s, "none"))
        {
            has_frame = 1;
            in_attack = 0;      /* this block has a real frame */
        }
    }
    if (in_attack && !has_frame)
        empty_attack = 1;
    free(buf);
    return has_frame || !empty_attack;
}

/* A weapon target must be a distinct model that has a usable attack anim.
 * Cached per model cache entry; reset with the probe cache. */
static int fb_weapon_target_form_usable(const s_model *base, int idx)
{
    fb_weapon_probe_t *p;
    if (fb_weapon_target_is_base(base, idx))
        return 0;
    if (!fb_weapon_sync_cache() || idx <= 0 ||
        (unsigned int)idx >= (unsigned int)models_cached)
        return 0;
    p = &fb_wprobe[idx];
    if (!p->form_checked)
    {
        const char *path = model_cache[idx].path;
        p->form_checked = 1;
        p->form_ok = (path && path[0] && fb_model_file_has_attack(path)) ? 1 : 0;
    }
    return p->form_ok;
}

/* Parses a model text file without loading the model. */
static int fb_weapon_probe_text(const char *path, int *out_widx, char *out_name, int out_size)
{
    char *buf = NULL;
    size_t size = 0;
    char *p;
    int type_item = 0, subtype_weapon = 0, widx = 0, bad = 0;
    int has_anim = 0, has_anim_ok = 0, in_script = 0;
    char nm[80];

    nm[0] = 0;
    if (!path || !path[0] || buffer_pakfile((char *)path, &buf, &size) != 1 || !buf)
        return 0;
    p = buf;
    while (p && *p)
    {
        char *line = p;
        char *nl = strpbrk(p, "\r\n");
        char *s, *key, *rest;
        if (nl)
        {
            *nl = 0;
            p = nl + 1;
            while (*p == '\r' || *p == '\n')
                p++;
        }
        else
            p = NULL;
        s = line;
        while (*s && isspace((unsigned char)*s))
            s++;
        if (!*s || *s == '#')
            continue;
        if (!has_anim)
        {
            if (in_script)
            {
                if (strstr(s, "end_script"))
                    in_script = 0;
                continue;
            }
            if (!strncmp(s, "@script", 7))
            {
                if (!strstr(s, "end_script"))
                    in_script = 1;
                continue;
            }
        }
        key = s;
        while (*s && !isspace((unsigned char)*s))
            s++;
        if (*s)
            *s++ = 0;
        while (*s && isspace((unsigned char)*s))
            s++;
        rest = s;

        if (fb_names_equal_ci(key, "anim") || fb_names_equal_ci(key, "animation"))
        {
            char an[32];
            size_t i = 0;
            has_anim = 1;
            while (rest[i] && !isspace((unsigned char)rest[i]) && i + 1 < sizeof(an))
            {
                an[i] = rest[i];
                i++;
            }
            an[i] = 0;
            if (fb_names_equal_ci(an, "idle") || fb_names_equal_ci(an, "spawn"))
                has_anim_ok = 1;
            continue;
        }
        if (has_anim)
            continue;   /* top-level properties precede the animations */

        if (fb_names_equal_ci(key, "type"))
        {
            char v[32];
            size_t i = 0;
            while (rest[i] && !isspace((unsigned char)rest[i]) && i + 1 < sizeof(v))
            {
                v[i] = rest[i];
                i++;
            }
            v[i] = 0;
            if (fb_names_equal_ci(v, "item"))
                type_item = 1;
        }
        else if (fb_names_equal_ci(key, "subtype"))
        {
            char v[32];
            size_t i = 0;
            while (rest[i] && !isspace((unsigned char)rest[i]) && i + 1 < sizeof(v))
            {
                v[i] = rest[i];
                i++;
            }
            v[i] = 0;
            if (fb_names_equal_ci(v, "weapon"))
                subtype_weapon = 1;
        }
        else if (fb_names_equal_ci(key, "weapnum"))
            widx = atoi(rest);
        else if (fb_names_equal_ci(key, "name"))
        {
            char *q = rest;
            char *e;
            size_t n;
            e = strchr(q, '#');
            if (e)
                *e = 0;
            while (*q && isspace((unsigned char)*q))
                q++;
            n = strlen(q);
            while (n > 0 && (isspace((unsigned char)q[n - 1]) || q[n - 1] == '"'))
                q[--n] = 0;
            if (n > 0 && q[0] == '"')
            {
                q++;
                n--;
            }
            if (n >= sizeof(nm))
                n = sizeof(nm) - 1;
            memcpy(nm, q, n);
            nm[n] = 0;
        }
        else if (fb_names_equal_ci(key, "score") || fb_names_equal_ci(key, "health") ||
                 fb_names_equal_ci(key, "mp") || fb_names_equal_ci(key, "makeinv") ||
                 fb_names_equal_ci(key, "reload") || fb_names_equal_ci(key, "use_add"))
        {
            if (atoi(rest) != 0)
                bad = 1;
        }
        else if (fb_names_equal_ci(key, "smartbomb"))
            bad = 1;
    }
    free(buf);
    if (!type_item || !subtype_weapon || widx <= 0 || bad || !has_anim_ok)
        return 0;
    if (out_widx)
        *out_widx = widx;
    if (out_name && out_size > 0)
        snprintf(out_name, (size_t)out_size, "%s", nm);
    return 1;
}

static int fb_weapon_probe_loaded(s_model *m, int *out_widx, char *out_name, int out_size)
{
    int bad;
    if (!m)
        return 0;
    bad = (m->score != 0) || (m->health != 0) || (m->mp != 0) ||
          (m->makeinv != 0) || (m->smartbomb != NULL) ||
          (m->name && fb_names_equal_ci(m->name, "Time"));
#if OB_ENGINE_NUM >= 7555
    bad = bad || (m->weapon_properties.use_add != 0);
#else
    bad = bad || (m->reload != 0);
#endif
    if (!(m->type & TYPE_ITEM) || m->subtype != SUBTYPE_WEAPON || bad)
        return 0;
#if OB_ENGINE_NUM >= 7555
    if (m->weapon_properties.weapon_index <= 0)
        return 0;
    if (!m->animation ||
        !((m->animation[ANI_IDLE] && m->animation[ANI_IDLE]->numframes) ||
          (m->animation[ANI_SPAWN] && m->animation[ANI_SPAWN]->numframes)))
        return 0;
    if (out_widx)
        *out_widx = m->weapon_properties.weapon_index;
#else
    if (m->weapnum <= 0)
        return 0;
    if (!m->animation ||
        !((m->animation[ANI_IDLE] && m->animation[ANI_IDLE]->numframes) ||
          (m->animation[ANI_SPAWN] && m->animation[ANI_SPAWN]->numframes)))
        return 0;
    if (out_widx)
        *out_widx = m->weapnum;
#endif
    if (out_name && out_size > 0)
        snprintf(out_name, (size_t)out_size, "%s",
                 (m->name && m->name[0]) ? m->name : "");
    return 1;
}

static int fb_weapon_probe_index(int idx)
{
    fb_weapon_probe_t *p;
    int widx = 0;
    char name[80];
    if (!fb_weapon_sync_cache() || idx <= 0 ||
        (unsigned int)idx >= (unsigned int)models_cached)
        return 0;
    p = &fb_wprobe[idx];
    if (p->probed)
        return p->is_item;
    p->probed = 1;
    p->is_item = 0;
    p->weapon_index = 0;
    p->name[0] = 0;
    name[0] = 0;
    if (model_cache[idx].model)
    {
        if (!fb_weapon_probe_loaded(model_cache[idx].model, &widx, name, (int)sizeof(name)))
            return 0;
    }
    else
    {
        const char *path = model_cache[idx].path;
        if (!path || !fb_weapon_probe_text(path, &widx, name, (int)sizeof(name)))
            return 0;
        if (!name[0])
            snprintf(name, sizeof(name), "%s", fb_weapon_index_name(idx));
    }
    if (widx <= 0)
        return 0;
    p->is_item = 1;
    p->weapon_index = widx;
    snprintf(p->name, sizeof(p->name), "%s",
             name[0] ? name : fb_weapon_index_name(idx));
    return 1;
}

static void fb_weapon_scan_items(void)
{
    unsigned int i, total;
    if (fb_weapon_scan_done)
        return;
    if (!fb_weapon_sync_cache())
        return;
    total = (unsigned int)models_cached;
    for (i = 0; i < total; i++)
    {
        if (!fb_weapon_probe_index((int)i))
            continue;
        if (!fb_weapon_model_loadable((int)i))
            continue;
        fb_weapon_has_items = 1;
    }
    fb_weapon_scan_done = 1;
}

static int fb_weapon_base_has_get(const s_model *base)
{
    return base && base->animation &&
           base->animation[ANI_GET] && base->animation[ANI_GET]->numframes > 0;
}

static int fb_weapon_player_can_pick(entity *e, const s_model *base)
{
    if (!e || !base || !fb_weapon_base_has_get(base))
        return 0;
#if OB_ENGINE_NUM >= 7555
    if (e->modeldata.weapon_properties.weapon_state & WEAPON_STATE_ANIMAL)
        return 0;
#else
    if (e->modeldata.animal == 2)
        return 0;
#endif
    return 1;
}

static int fb_weapon_item_usable(const s_model *base, int idx)
{
    fb_weapon_probe_t *p;
    int target;
    if (!base || !fb_weapon_sync_cache() || idx <= 0 ||
        (unsigned int)idx >= (unsigned int)models_cached)
        return 0;
    if (!fb_weapon_probe_index(idx))
        return 0;
    p = &fb_wprobe[idx];
    if (!fb_weapon_model_loadable(idx))
        return 0;
    target = fb_model_weapon_index(base, p->weapon_index);
    if (target <= 0)
        return 0;
    return fb_weapon_target_form_usable(base, target) &&
           fb_weapon_model_loadable(target);
}

static int fb_weapon_token_valid(const s_model *base, int token)
{
    if (!base || token <= 0)
        return 0;
    if (token & FB_WEAPON_FALLBACK_BIT)
    {
        int slot = token & ~FB_WEAPON_FALLBACK_BIT;
        int target;
        fb_weapon_scan_items();
        if (fb_weapon_has_items)
            return 0;
        target = fb_model_weapon_index(base, slot);
        return target > 0 && !fb_weapon_target_is_base(base, target) &&
               fb_weapon_model_loadable(target);
    }
    return fb_weapon_item_usable(base, token - 1);
}

/* Menu display name: model display name with underscores as spaces and the
 * first letter of each word capitalised.  Quotes/extra whitespace are
 * stripped; a trailing/leading underscore becomes a trimmed space. */
static void fb_weapon_clean_name(const char *raw, char *out, size_t cap)
{
    char tmp[160];
    size_t o = 0, n;
    int i, word_start = 1;
    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (!raw)
        return;
    fb_clean_model_name(raw, tmp, sizeof(tmp));
    n = strlen(tmp);
    for (i = 0; i < (int)n && o + 1 < cap; i++)
    {
        unsigned char c = (unsigned char)tmp[i];
        if (c == '_' || isspace(c))
        {
            if (o > 0 && out[o - 1] != ' ')
            {
                out[o++] = ' ';
                word_start = 1;
            }
        }
        else
        {
            if (word_start && isalpha(c))
            {
                c = (unsigned char)toupper(c);
                word_start = 0;
            }
            else if (!isspace(c))
                word_start = 0;
            out[o++] = (char)c;
        }
    }
    while (o > 0 && out[o - 1] == ' ')
        o--;
    out[o] = 0;
}

static void fb_weapon_item_clean_name(int idx, char *out, size_t cap)
{
    fb_weapon_probe_t *p = &fb_wprobe[idx];
    fb_weapon_clean_name(p->name[0] ? p->name : fb_weapon_index_name(idx), out, cap);
}

/* Builds the item label for one usable result.  Normally just the clean
 * name.  A minimal "(weapon N)" distinguisher is added only when another
 * usable item has the same clean name, or when the model has no real name. */
static void fb_weapon_item_display(const s_model *base, int idx,
                                   char *out, size_t cap)
{
    char base_name[96];
    unsigned int j, total;
    int duplicate = 0, dup_ord = 1;
    int widx = fb_wprobe[idx].weapon_index;

    fb_weapon_item_clean_name(idx, base_name, sizeof(base_name));
    total = (unsigned int)models_cached;
    for (j = 0; j < total; j++)
    {
        char other[96];
        if ((int)j == idx || !fb_weapon_probe_index((int)j))
            continue;
        if (!fb_weapon_item_usable(base, (int)j))
            continue;
        fb_weapon_item_clean_name((int)j, other, sizeof(other));
        if (strcmp(base_name, other) != 0)
            continue;
        duplicate = 1;
        if ((int)j < idx && fb_wprobe[j].weapon_index == widx)
            dup_ord++;
    }
    if (base_name[0] && duplicate)
    {
        if (dup_ord > 1)
            snprintf(out, cap, "%s (weapon %d #%d)", base_name, widx, dup_ord);
        else
            snprintf(out, cap, "%s (weapon %d)", base_name, widx);
    }
    else if (base_name[0])
        snprintf(out, cap, "%s", base_name);
    else
    {
        /* No real name at all: minimal fallback distinguisher only. */
        if (widx > 0)
            snprintf(out, cap, "Weapon %d", widx);
        else
            snprintf(out, cap, "Weapon %d", idx + 1);
        if (duplicate)
            snprintf(out + strlen(out), cap > strlen(out) ? cap - strlen(out) : 0,
                     " #%d", idx + 1);
    }
}

/* Enumerates usable weapon item models for player `port`.  With want_index
 * < 0 returns the count; otherwise fills token/display name for that 0-based
 * entry and returns 1, or 0 if there is no such entry. */
static int fb_weapon_enum(int port, int want_index, int *out_slot, char *out_name, int out_size)
{
    entity *e = fb_weapon_player(port);
    s_model *base;
    unsigned int i, total;
    int count = 0;

    if (out_name && out_size > 0)
        out_name[0] = 0;
    if (!e || !fb_weapon_sync_cache())
        return 0;
    base = fb_weapon_base_model(e);
    if (!fb_weapon_player_can_pick(e, base))
        return 0;
    fb_weapon_scan_items();
    total = (unsigned int)models_cached;
    for (i = 0; i < total; i++)
    {
        fb_weapon_probe_t *p;
        char display[128];
        int token;
        if (!fb_weapon_probe_index((int)i))
            continue;
        if (!fb_weapon_item_usable(base, (int)i))
            continue;
        p = &fb_wprobe[i];
        token = FB_WEAPON_ITEM_TOKEN(i);
        if (want_index >= 0 && count == want_index)
        {
            if (out_slot)
                *out_slot = token;
            if (out_name && out_size > 0)
            {
                fb_weapon_item_display(base, (int)i, display, sizeof(display));
                snprintf(out_name, (size_t)out_size, "%s", display);
            }
            return 1;
        }
        count++;
    }
    if (fb_weapon_has_items)
        return want_index < 0 ? count : 0;

    /* Fallback for games that define no weapon item models at all: list
     * alternate model forms that the character's weapons list references. */
    {
        int slot, nslots = fb_model_weapon_count(base);
        int seen[256], nseen = 0;
        for (slot = 1; slot <= nslots; slot++)
        {
            int idx = fb_model_weapon_index(base, slot);
            const char *name;
            char base_name[96], display[128];
            int k, dup = 0, dup_count = 0;
            int s2;
            if (idx <= 0 || fb_weapon_target_is_base(base, idx) ||
                !fb_weapon_model_loadable(idx))
                continue;
            for (k = 0; k < nseen; k++)
                if (seen[k] == idx)
                {
                    dup = 1;
                    break;
                }
            if (dup)
                continue;
            name = fb_weapon_index_name(idx);
            if (!name[0])
                continue;
            if (nseen < (int)(sizeof(seen) / sizeof(seen[0])))
                seen[nseen++] = idx;
            if (want_index >= 0 && count == want_index)
            {
                int seen2[256], nseen2 = 0;
                if (out_slot)
                    *out_slot = FB_WEAPON_FALLBACK_BIT | slot;
                if (out_name && out_size > 0)
                {
                    fb_weapon_clean_name(name, base_name, sizeof(base_name));
                    for (s2 = 1; s2 <= nslots; s2++)
                    {
                        int idx2 = fb_model_weapon_index(base, s2);
                        const char *n2;
                        char clean2[96];
                        int k2, d2 = 0;
                        if (idx2 <= 0 || fb_weapon_target_is_base(base, idx2) ||
                            !fb_weapon_model_loadable(idx2))
                            continue;
                        for (k2 = 0; k2 < nseen2; k2++)
                            if (seen2[k2] == idx2)
                            {
                                d2 = 1;
                                break;
                            }
                        if (d2)
                            continue;
                        if (nseen2 < (int)(sizeof(seen2) / sizeof(seen2[0])))
                            seen2[nseen2++] = idx2;
                        n2 = fb_weapon_index_name(idx2);
                        if (!n2[0])
                            continue;
                        fb_weapon_clean_name(n2, clean2, sizeof(clean2));
                        if (strcmp(clean2, base_name) == 0)
                            dup_count++;
                    }
                    if (base_name[0] && dup_count > 1)
                        snprintf(display, sizeof(display), "%s (slot %d)", base_name, slot);
                    else if (base_name[0])
                        snprintf(display, sizeof(display), "%s", base_name);
                    else
                        snprintf(display, sizeof(display), "Weapon %d", slot);
                    snprintf(out_name, (size_t)out_size, "%s", display);
                }
                return 1;
            }
            count++;
        }
    }
    return want_index < 0 ? count : 0;
}

static void fb_weapon_mark_level(int p)
{
    const char *name = (level && level->name) ? level->name : "";
    fb_weapon_level[p] = level;
    snprintf(fb_weapon_level_name[p], sizeof(fb_weapon_level_name[p]), "%s", name);
    fb_weapon_level_idx[p] = current_level;
}

static void fb_weapon_drop_held(entity *e)
{
    if (!e || !e->weapent)
        return;
    if (!e->weapent->exists)
    {
        e->weapent = NULL;
        return;
    }
#if OB_ENGINE_NUM == 8025
    dropweapon(e, 2);
#else
    {
        entity *saved_self = self;
        self = e;
        dropweapon(2);
        self = saved_self;
    }
#endif
}

static int fb_weapon_apply_none(int p)
{
    entity *e = fb_weapon_player(p);
    if (!e || fb_player_health(e) <= 0)
        return 0;
    fb_weapon_drop_held(e);
    set_weapon(e, 0, 0);
    return 1;
}

static int fb_weapon_apply_list_slot(int p, int slot)
{
    entity *e = fb_weapon_player(p);
    s_model *base;
    int idx;
    if (!e || fb_player_health(e) <= 0)
        return 0;
    base = fb_weapon_base_model(e);
    if (!base || slot <= 0)
        return 0;
    idx = fb_model_weapon_index(base, slot);
    if (idx <= 0 || !model_cache)
        return 0;
    if (fb_weapon_target_is_base(base, idx) || !fb_weapon_model_loadable(idx))
        return 0;
    if (!model_cache[idx].model &&
        !fb_load_cache_index((unsigned int)idx, "weapon"))
        return 0;
    if (!model_cache[idx].model)
        return 0;
    if (e->weapent)
    {
        int held;
#if OB_ENGINE_NUM >= 7555
        held = e->weapent->modeldata.weapon_properties.weapon_index;
#else
        held = e->weapent->modeldata.weapnum;
#endif
        if (held != slot)
            fb_weapon_drop_held(e);
    }
    if (fb_model_weapon_index(&e->modeldata, slot) != idx)
        set_weapon(e, 0, 0);
    set_weapon(e, slot, 0);
    fb_weapon_ent[p] = e;
    fb_weapon_mark_level(p);
    return 1;
}

static void fb_weapon_hide_failed_item(entity *item)
{
    if (!item)
        return;
#if OB_ENGINE_NUM == 3711
    item->z = 100000;
#else
    item->position.z = 100000;
#endif
}

static entity *fb_weapon_spawn_item_at(entity *e, int idx, s_model *model)
{
#if OB_ENGINE_NUM == 3711
    return spawn(e->x, e->z, e->a, e->direction, NULL, idx, model);
#elif OB_ENGINE_NUM <= 6391
    return spawn(e->position.x, e->position.z, e->position.y,
                 e->direction, NULL, idx, model);
#else
    return spawn(e->position.x, e->position.z, e->position.y,
                 (e_direction)e->direction, NULL, idx, model);
#endif
}

static int fb_weapon_apply_item(int p, int cache_index)
{
    entity *e = fb_weapon_player(p);
    s_model *base, *item_model, *target_model;
    fb_weapon_probe_t *probe;
    entity *item, *saved_self;
    int target;

    if (!e || fb_player_health(e) <= 0)
        return 0;
    base = fb_weapon_base_model(e);
    if (!base || !fb_weapon_sync_cache())
        return 0;
    if (!fb_weapon_probe_index(cache_index))
        return 0;
    probe = &fb_wprobe[cache_index];
    if (!fb_weapon_model_loadable(cache_index))
        return 0;
    target = fb_model_weapon_index(base, probe->weapon_index);
    if (target <= 0 || !fb_weapon_target_form_usable(base, target) ||
        !fb_weapon_model_loadable(target))
        return 0;
    if (!model_cache[cache_index].model)
    {
        if (!fb_load_cache_index((unsigned int)cache_index, "weapon-item"))
            return 0;
    }
    item_model = model_cache[cache_index].model;
    if (!item_model)
        return 0;
    if (!model_cache[target].model)
    {
        if (!fb_load_cache_index((unsigned int)target, "weapon"))
            return 0;
    }
    target_model = model_cache[target].model;
    if (!target_model)
        return 0;

    item = fb_weapon_spawn_item_at(e, cache_index, item_model);
    if (!item || !item->exists)
        return 0;

    saved_self = self;
    self = e;
#if OB_ENGINE_NUM <= 4153
    execute_didhit_script(item, e, 0, 0, item->modeldata.subtype,
                          0, 0, 0, 0, 0);
#else
    do_item_script(e, item);
#endif
    self = e;
    didfind_item(item);
    self = saved_self;

    if (!e->exists || e->weapent != item)
    {
        /* The engine did not take the weapon branch (a game script or model
         * property took over); make sure the spawned item is not left lying
         * at the player's feet. */
        fb_weapon_hide_failed_item(item);
        return 0;
    }
    fb_weapon_ent[p] = e;
    fb_weapon_mark_level(p);
    return 1;
}

static int fb_weapon_apply_token(int p, int token)
{
    if (token <= 0)
        return fb_weapon_apply_none(p);
    if (token & FB_WEAPON_FALLBACK_BIT)
        return fb_weapon_apply_list_slot(p, token & ~FB_WEAPON_FALLBACK_BIT);
    return fb_weapon_apply_item(p, token - 1);
}

/* Validates that the stored choice still belongs to the current character,
 * level and model cache.  Called every frame and before status/menu queries. */
static void fb_weapon_validate(int p)
{
    entity *e;
    s_model *base;

    if (p < 0 || p >= MAX_PLAYERS)
        return;
    if (!fb_weapon_sync_cache())
        return;
    e = fb_weapon_player(p);
    base = e ? fb_weapon_base_model(e) : NULL;

    if (fb_weapon_sel[p] > 0 || fb_weapon_pending[p])
    {
        /* Level change clears the gift: the new stage uses its own rules.
         * The engine frees and reuses the s_level allocation, so compare the
         * level name/index as well as the pointer. */
        if (fb_weapon_level[p])
        {
            const char *lname = (level && level->name) ? level->name : "";
            if (!level || level != fb_weapon_level[p] ||
                current_level != fb_weapon_level_idx[p] ||
                strcmp(lname, fb_weapon_level_name[p]) != 0)
            {
                fb_weapon_clear(p);
                return;
            }
        }
        /* Character change clears the gift rather than applying it to the
         * wrong character. */
        if (base && fb_weapon_base[p] && base != fb_weapon_base[p])
        {
            fb_weapon_clear(p);
            return;
        }
        if (fb_weapon_sel[p] > 0 && base &&
            !fb_weapon_token_valid(base, fb_weapon_sel[p]))
        {
            fb_weapon_clear(p);
            return;
        }
    }
}

static void fb_weapon_tick(void)
{
    int p;

    for (p = 0; p < MAX_PLAYERS; p++)
    {
        entity *e;
        s_model *base;

        if (!fb_weapon_sel[p] && !fb_weapon_pending[p] && !fb_weapon_base[p] &&
            !fb_weapon_ent[p])
            continue;
        fb_weapon_validate(p);
        e = fb_weapon_player(p);
        base = e ? fb_weapon_base_model(e) : NULL;

        if (fb_weapon_pending[p])
        {
            int applied = fb_weapon_pending_sel[p];
            if (!e || fb_player_health(e) <= 0)
                continue;
            if (fb_weapon_apply_token(p, applied))
            {
                fb_weapon_pending[p] = 0;
                fb_weapon_pending_sel[p] = 0;
                if (applied > 0)
                {
                    fb_weapon_sel[p] = applied;
                    fb_weapon_base[p] = base;
                    fb_weapon_mark_level(p);
                }
                else
                {
                    fb_weapon_clear(p);
                }
            }
            else
            {
                fb_weapon_clear(p);
            }
            continue;
        }

        if (fb_weapon_sel[p] > 0)
        {
            if (!e || fb_player_health(e) <= 0)
            {
                /* Dead / between respawn: keep the choice for the same
                 * character but never touch a dead entity. */
                fb_weapon_ent[p] = NULL;
                continue;
            }
            if (!base || base != fb_weapon_base[p] ||
                !fb_weapon_token_valid(base, fb_weapon_sel[p]))
            {
                fb_weapon_clear(p);
                continue;
            }
            if (fb_weapon_ent[p] != e)
            {
                if (fb_weapon_apply_token(p, fb_weapon_sel[p]))
                    fb_weapon_fail[p] = 0;
                else if (++fb_weapon_fail[p] < 5)
                    fb_weapon_ent[p] = NULL;
                else
                {
                    /* The game will not take it: stop trying. */
                    fb_weapon_fail[p] = 0;
                    fb_weapon_clear(p);
                }
            }
        }
    }
}

int fb_weapon_count(int port)
{
    fb_weapon_validate(port);
    return fb_weapon_enum(port, -1, NULL, NULL, 0);
}

int fb_weapon_info(int port, int index, int *slot, char *name, int name_size)
{
    fb_weapon_validate(port);
    if (index < 0)
        return 0;
    return fb_weapon_enum(port, index, slot, name, name_size);
}

int fb_weapon_selected(int port)
{
    fb_weapon_validate(port);
    if (port < 0 || port >= MAX_PLAYERS)
        return 0;
    return fb_weapon_sel[port];
}

int fb_weapon_select(int port, int token)
{
    entity *e;
    s_model *base;

    if (port < 0 || port >= MAX_PLAYERS)
        return 0;
    e = fb_weapon_player(port);
    if (!e || fb_player_health(e) <= 0)
        return 0;
    if (!fb_weapon_sync_cache())
        return 0;
    base = fb_weapon_base_model(e);
    if (!base || !fb_weapon_player_can_pick(e, base))
        return 0;
    if (token < 0)
        return 0;
    if (token > 0 && !fb_weapon_token_valid(base, token))
        return 0;

    fb_weapon_sel[port] = token;
    fb_weapon_base[port] = base;
    fb_weapon_mark_level(port);
    fb_weapon_ent[port] = NULL;
    fb_weapon_pending[port] = 1;
    fb_weapon_pending_sel[port] = token;
    fb_weapon_sel_item[port][0] = 0;
    fb_weapon_sel_windex[port] = 0;
    if (token > 0)
    {
        if (token & FB_WEAPON_FALLBACK_BIT)
        {
            int slot = token & ~FB_WEAPON_FALLBACK_BIT;
            int idx = fb_model_weapon_index(base, slot);
            snprintf(fb_weapon_sel_item[port], sizeof(fb_weapon_sel_item[port]), "%s",
                     idx > 0 ? fb_weapon_index_name(idx) : "");
            fb_weapon_sel_windex[port] = slot;
        }
        else
        {
            int idx = token - 1;
            if (fb_weapon_probe_index(idx))
            {
                snprintf(fb_weapon_sel_item[port], sizeof(fb_weapon_sel_item[port]), "%s",
                         fb_wprobe[idx].name);
                fb_weapon_sel_windex[port] = fb_wprobe[idx].weapon_index;
            }
        }
    }
    return 1;
}

static unsigned long fb_status_tick;
static int fb_onehit_kills;
static int fb_onehit_alive;
static int fb_enemies_at_one;

static void fb_cheat_status_write(void)
{
    FILE *f;
    unsigned int i;
    int p;
    int playable = 0, secret_selectable = 0;
    const char *character = "";
    char escaped[1024];

    if (!fb_cheat_status[0])
        return;
    if (player[0].ent && player[0].ent->exists)
    {
        entity *e = player[0].ent;
        s_model *pm = e->defaultmodel ? e->defaultmodel : e->model;
        if (pm && pm->type == TYPE_PLAYER && pm->name)
            character = pm->name;
        else if (e->model && e->model->type == TYPE_PLAYER && e->model->name)
            character = e->model->name;
        else if ((e->modeldata.type & TYPE_PLAYER) && e->modeldata.name)
            character = e->modeldata.name;
    }
    if (model_cache)
    {
        for (i = 0; i < models_cached; i++)
        {
            if (fb_cache_entry_is_player_status(i))
            {
                playable++;
                if (fb_cache_entry_is_secret(i) && model_cache[i].selectable)
                    secret_selectable++;
            }
        }
    }
    f = fopen(fb_cheat_status, "a");
    if (!f)
        return;
    ob_json_escape(character, escaped, sizeof(escaped), OB_JSON_PLAIN);
    fprintf(f, "{\"type\":\"cheat_state\",\"engine\":%d,\"tick\":%lu,\"character\":\"%s\",\"playable\":%d,\"secret_selectable\":%d,\"lives\":[",
            OB_ENGINE_NUM, fb_status_tick, escaped, playable, secret_selectable);
    for (p = 0; p < MAX_PLAYERS; p++)
        fprintf(f, "%s%d", p ? "," : "", (int)player[p].lives);
    fputs("],\"credits\":[", f);
    for (p = 0; p < MAX_PLAYERS; p++)
        fprintf(f, "%s%d", p ? "," : "", (int)player[p].credits);
    fputs("],\"health\":[", f);
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        entity *e = player[p].ent;
        fprintf(f, "%s%d", p ? "," : "", (e && e->exists) ? fb_player_health(e) : 0);
    }
    fputs("],\"max_health\":[", f);
    for (p = 0; p < MAX_PLAYERS; p++)
    {
        entity *e = player[p].ent;
        fprintf(f, "%s%d", p ? "," : "", (e && e->exists) ? fb_player_max_health(e) : 0);
    }
    fputs("],\"ammo\":[", f);
    for (p = 0; p < MAX_PLAYERS; p++)
        fprintf(f, "%s%d", p ? "," : "", fb_player_ammo(player[p].ent));
    fputs("],\"mp\":[", f);
    for (p = 0; p < MAX_PLAYERS; p++)
        fprintf(f, "%s%d", p ? "," : "", fb_player_mp(player[p].ent));
    fputs("],\"max_mp\":[", f);
    for (p = 0; p < MAX_PLAYERS; p++)
        fprintf(f, "%s%d", p ? "," : "", fb_player_max_mp(player[p].ent));
    {
        entity *we = player[0].ent;
        const char *wm = "";
        char wesc[256];
        char wiesc[256], wentsc[256];
        int wsel;
        int widx = 0;
        const char *witem = "";
        const char *wheld = "";
        int wammo;
        if (we && we->exists && we->model && we->model->name)
            wm = we->model->name;
        wsel = fb_weapon_selected(0);
        if (wsel > 0)
        {
            witem = fb_weapon_sel_item[0];
            widx = fb_weapon_sel_windex[0];
        }
        if (we && we->exists && we->weapent && we->weapent->exists)
        {
            if (we->weapent->model && we->weapent->model->name)
                wheld = we->weapent->model->name;
            else if (we->weapent->name[0])
                wheld = we->weapent->name;
        }
        wammo = fb_player_ammo(we);
        ob_json_escape(wm, wesc, sizeof(wesc), OB_JSON_PLAIN);
        ob_json_escape(witem, wiesc, sizeof(wiesc), OB_JSON_PLAIN);
        ob_json_escape(wheld, wentsc, sizeof(wentsc), OB_JSON_PLAIN);
        fprintf(f, "],\"cheat_special\":%d,\"weapon_slot\":%d,\"weapon_model\":\"%s\","
                   "\"weapon_item\":\"%s\",\"weapon_index\":%d,\"weapent\":\"%s\",\"weapon_ammo\":%d,"
                   "\"cheat_ammo\":%d,\"enemies\":%d,\"enemies_at_one\":%d,\"onehit_kills\":%d}\n",
                fb_special_cheat_enabled() ? 1 : 0, wsel, wesc,
                wiesc, widx, wentsc, wammo,
                fb_ammo_cheat_enabled() ? 1 : 0, fb_onehit_alive, fb_enemies_at_one, fb_onehit_kills);
    }
    fclose(f);
}

/* --capture-force-gameover: end the current level as a game over. Newer engines
 * already implement level->force_gameover (used by their forcegameover script
 * command); 3711/4153 do not, so zero lives/credits, kill the players and end
 * the level the same way playlevel()/playgame() expect. */
static void fb_force_gameover_apply(void)
{
    int i;

#if OB_ENGINE_NUM >= 6330
    if (level)
        level->force_gameover = 1;
#else
    if (!level)
        return;
    for (i = 0; i < MAX_PLAYERS; i++)
    {
        player[i].lives = 0;
        if (noshare)
            player[i].credits = 0;
        if (player[i].ent && player[i].ent->exists)
            kill(player[i].ent);
        player[i].ent = NULL;
    }
    if (!noshare)
        credits = 0;
    endgame |= 1;
#endif
}

/* Test player only (read by fb_engine_get_capture_info): remember entities that
 * really damaged a player.  Health has to drop while the player is in pain or
 * falling from that opponent, so special-move costs and being touched or hit by
 * the player do not count.  Sampled before the health cheat refills. */
#define FB_DAMAGERS 16
static entity *fb_damagers[FB_DAMAGERS];
static int fb_damager_next;
static int fb_seen_health[MAX_PLAYERS];
static entity *fb_seen_player[MAX_PLAYERS];

static void fb_note_damage(int p, entity *e, int health)
{
    if (fb_seen_player[p] == e && health < fb_seen_health[p] &&
        (e->inpain || e->falling) && e->opponent && e->opponent != e)
    {
        fb_damagers[fb_damager_next] = e->opponent;
        fb_damager_next = (fb_damager_next + 1) % FB_DAMAGERS;
    }
    fb_seen_player[p] = e;
    fb_seen_health[p] = health;
}

/* Player-invisibility targeting filter: while the stealth toggle is on,
 * player entities are not valid targets (and custom_target falls back). */
static int fb_cheat_blocks_target(entity *target)
{
    return fb_cheat_stealth && target && (target->modeldata.type & TYPE_PLAYER);
}

#if OB_ENGINE_NUM <= 4153
#define FB_CHEAT_TIME time
#else
#define FB_CHEAT_TIME _time
#endif

#define FB_NATIVE_LIVES    (1u << 0)
#define FB_NATIVE_CREDITS  (1u << 1)
#define FB_NATIVE_HEALTH   (1u << 2)
#define FB_NATIVE_AMMO     (1u << 3)
#define FB_NATIVE_ENERGY   (1u << 4)

/* Bits/flags the host turned on in the engine's native cheat flags.  Turning
 * a host toggle off clears only what the host set; values the game set itself
 * are left alone. */
static unsigned int fb_host_native_owned;

static void fb_native_cheats_apply(void)
{
#if OB_ENGINE_NUM >= 7555
    unsigned int want = 0;
    unsigned int add;

    if (fb_cheat_lives) want |= CHEAT_OPTIONS_LIVES_ACTIVE;
    if (fb_cheat_credits) want |= CHEAT_OPTIONS_CREDITS_ACTIVE;
    if (fb_cheat_health) want |= CHEAT_OPTIONS_HEALTH_ACTIVE;
    if (fb_cheat_ammo) want |= CHEAT_OPTIONS_AMMO_ACTIVE;
    if (fb_cheat_special) want |= CHEAT_OPTIONS_ENERGY_ACTIVE;
    global_config.cheats &= ~(e_cheat_options)(fb_host_native_owned & ~want);
    fb_host_native_owned &= want;
    add = want & ~(unsigned int)global_config.cheats;
    global_config.cheats |= (e_cheat_options)add;
    fb_host_native_owned |= add;
#else
    if (fb_cheat_lives)
    {
        if (!livescheat) { livescheat = 1; fb_host_native_owned |= FB_NATIVE_LIVES; }
    }
    else if (fb_host_native_owned & FB_NATIVE_LIVES)
    {
        livescheat = 0;
        fb_host_native_owned &= ~FB_NATIVE_LIVES;
    }
    if (fb_cheat_credits)
    {
        if (!creditscheat) { creditscheat = 1; fb_host_native_owned |= FB_NATIVE_CREDITS; }
    }
    else if (fb_host_native_owned & FB_NATIVE_CREDITS)
    {
        creditscheat = 0;
        fb_host_native_owned &= ~FB_NATIVE_CREDITS;
    }
    if (fb_cheat_health)
    {
        if (!healthcheat) { healthcheat = 1; fb_host_native_owned |= FB_NATIVE_HEALTH; }
    }
    else if (fb_host_native_owned & FB_NATIVE_HEALTH)
    {
        healthcheat = 0;
        fb_host_native_owned &= ~FB_NATIVE_HEALTH;
    }
    if (fb_cheat_ammo)
    {
        if (!ammocheat) { ammocheat = 1; fb_host_native_owned |= FB_NATIVE_AMMO; }
    }
    else if (fb_host_native_owned & FB_NATIVE_AMMO)
    {
        ammocheat = 0;
        fb_host_native_owned &= ~FB_NATIVE_AMMO;
    }
#endif
}

/* Invulnerability via the engine's own invincible/invinctime mechanism.
 * The original pair is captured per player and restored when toggled off;
 * a game-set invincible value changed while the toggle is on is preserved. */
#define FB_INV_REFRESH 1000000u
static entity *fb_inv_ent[MAX_PLAYERS];
static int fb_inv_owned[MAX_PLAYERS];
static unsigned int fb_inv_orig_inv[MAX_PLAYERS];
static unsigned int fb_inv_last_inv[MAX_PLAYERS];
static uint64_t fb_inv_orig_time[MAX_PLAYERS];
static uint64_t fb_inv_last_time[MAX_PLAYERS];

static int fb_inv_any_owned(void)
{
    int p;
    for (p = 0; p < MAX_PLAYERS; p++)
        if (fb_inv_owned[p])
            return 1;
    return 0;
}

static int fb_inv_ptr_live(entity *e)
{
    int i;
    if (!e || !ent_list)
        return 0;
    for (i = 0; i < ent_max; i++)
        if (ent_list[i] == e && e->exists)
            return 1;
    return 0;
}

static void fb_inv_restore_slot(int p)
{
    if (fb_inv_owned[p] && fb_inv_ent[p] && fb_inv_ptr_live(fb_inv_ent[p]))
    {
        entity *e = fb_inv_ent[p];
#if OB_ENGINE_NUM >= 7555
        e->invincible = (e_invincible_state)fb_inv_orig_inv[p];
#else
        e->invincible = (int)fb_inv_orig_inv[p];
#endif
        e->invinctime = fb_inv_orig_time[p];
    }
    fb_inv_owned[p] = 0;
    fb_inv_ent[p] = NULL;
}

static void fb_inv_apply_player(int p)
{
    entity *e = player[p].ent;
    unsigned int cur_inv, forced;
    uint64_t cur_time;

    if (!e || !e->exists || !(e->modeldata.type & TYPE_PLAYER))
    {
        fb_inv_restore_slot(p);
        return;
    }
    if (fb_inv_owned[p] && fb_inv_ent[p] != e)
        fb_inv_restore_slot(p);
    if (!fb_inv_owned[p] || fb_inv_ent[p] != e)
    {
        fb_inv_ent[p] = e;
        fb_inv_owned[p] = 1;
        fb_inv_orig_inv[p] = (unsigned int)e->invincible;
        fb_inv_last_inv[p] = fb_inv_orig_inv[p];
        fb_inv_orig_time[p] = (uint64_t)e->invinctime;
        fb_inv_last_time[p] = fb_inv_orig_time[p];
    }

    cur_inv = (unsigned int)e->invincible;
    cur_time = (uint64_t)e->invinctime;
    if (cur_inv != fb_inv_last_inv[p])
    {
#if OB_ENGINE_NUM >= 7555
        fb_inv_orig_inv[p] = (cur_inv & ~(unsigned int)INVINCIBLE_INTANGIBLE) |
                             (fb_inv_orig_inv[p] & (unsigned int)INVINCIBLE_INTANGIBLE);
#else
        fb_inv_orig_inv[p] = cur_inv;
#endif
        if (cur_time != fb_inv_last_time[p])
            fb_inv_orig_time[p] = cur_time;
    }
    else if (cur_time != fb_inv_last_time[p])
    {
        uint64_t now = (uint64_t)FB_CHEAT_TIME;
        /* ignore pause-style +1 ticks on our far-future refresh */
        if (cur_time < now + FB_INV_REFRESH / 2)
        {
            /* The game set a normal expiry while our toggle was on; it also
             * owns the invincible value now. */
            fb_inv_orig_time[p] = cur_time;
            fb_inv_orig_inv[p] = cur_inv;
        }
    }

#if OB_ENGINE_NUM >= 7555
    forced = (fb_inv_orig_inv[p] & ~(unsigned int)INVINCIBLE_INTANGIBLE) |
             (unsigned int)INVINCIBLE_INTANGIBLE;
    e->invincible = (e_invincible_state)forced;
#else
    forced = 1;
    e->invincible = 1;
#endif
    e->invinctime = (uint64_t)FB_CHEAT_TIME + FB_INV_REFRESH;
    fb_inv_last_inv[p] = forced;
    fb_inv_last_time[p] = (uint64_t)e->invinctime;
}

static void fb_invincible_cheats_apply(void)
{
    int p;
    if (fb_cheat_invincible)
    {
        for (p = 0; p < MAX_PLAYERS; p++)
            fb_inv_apply_player(p);
    }
    else if (fb_inv_any_owned())
    {
        for (p = 0; p < MAX_PLAYERS; p++)
            if (fb_inv_owned[p])
                fb_inv_restore_slot(p);
    }
}

/* Applied at the start of update_ents(): before the engine/scripts process a
 * frame, so a script that lowers lives/health is overwritten on the next one. */
void fb_cheats_apply(void)
{
    int p;
    int i;
    int any = fb_cheat_lives || fb_cheat_credits || fb_cheat_health || fb_cheat_onehit ||
              fb_cheat_ammo || fb_cheat_stealth || fb_cheat_invincible || fb_cheat_hidden ||
              fb_cheat_special;

    fb_status_tick++;
    if (fb_unlock_secrets)
        fb_unlock_secrets_apply();
    if (fb_force_gameover_ptr && *fb_force_gameover_ptr)
    {
        *fb_force_gameover_ptr = 0;
        fb_force_gameover_apply();
    }
    /* Always run the ownership/restore paths, even after the last toggle is
     * switched off, so native flags and invincibility return to the game. */
    fb_native_cheats_apply();
    fb_invincible_cheats_apply();
    fb_weapon_tick();
    fb_special_gauge_apply();
    if (!any)
    {
        if (fb_cheat_status[0] && (fb_status_tick % 60) == 0)
            fb_cheat_status_write();
        return;
    }

    for (p = 0; p < MAX_PLAYERS; p++)
    {
        entity *e = player[p].ent;
        int cur_lives = (int)player[p].lives;
        int cur_health = (e && e->exists) ? fb_player_health(e) : 0;

        if (fb_cheat_lives)
        {
            /* Only once a player entity exists: before select/spawn the player
             * array can hold stale or zeroed pointers (3711 used to keep old
             * entities after kill_all()), and writing lives then crashed mods. */
            if (!e || !e->exists || !(e->modeldata.type & TYPE_PLAYER))
                continue;
            if (cur_lives > fb_high_lives[p])
                fb_high_lives[p] = cur_lives;
            if (fb_high_lives[p] < PLAYER_LIVES)
                fb_high_lives[p] = PLAYER_LIVES;
            if (fb_high_lives[p] > 99)
                fb_high_lives[p] = 99;
            if (fb_high_lives[p] < 1)
                fb_high_lives[p] = 1;
            if (cur_lives < fb_high_lives[p])
            {
                if (++fb_blocked_lives[p] >= 30 && !fb_blocked_lives_reported[p])
                {
                    fb_blocked_lives_reported[p] = 1;
                    writeToLogFile("cheat blocked by script: lives (player %d)\n", p + 1);
                    writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"lives\",\"status\":\"blocked_by_script\",\"player\":%d}\n", p + 1);
                }
            }
            else
            {
                fb_blocked_lives[p] = 0;
            }
            if (cur_lives >= 0 && cur_lives <= 999)
                player[p].lives = (unsigned)fb_high_lives[p];
        }

        if (fb_cheat_credits && e && e->exists && (e->modeldata.type & TYPE_PLAYER))
        {
            int cur_credits = (int)player[p].credits;
            if (cur_credits > fb_high_credits[p])
                fb_high_credits[p] = cur_credits;
            if (fb_high_credits[p] < CONTINUES)
                fb_high_credits[p] = CONTINUES;
            if (fb_high_credits[p] < 0)
                fb_high_credits[p] = 0;
            if (fb_high_credits[p] > 9999)
                fb_high_credits[p] = 9999;
            if (cur_credits < fb_high_credits[p])
                player[p].credits = (unsigned)fb_high_credits[p];
        }

        if (fb_cheat_health && e && e->exists && (e->modeldata.type & TYPE_PLAYER))
        {
            int maxhp = fb_player_max_health(e);
            if (maxhp > 0)
            {
                if (cur_health < maxhp)
                {
                    if (++fb_blocked_health[p] >= 30 && !fb_blocked_health_reported[p])
                    {
                        fb_blocked_health_reported[p] = 1;
                        writeToLogFile("cheat blocked by script: health (player %d)\n", p + 1);
                        writeToLogFile("ROMBOR_CHEAT_JSON {\"cheat\":\"health\",\"status\":\"blocked_by_script\",\"player\":%d}\n", p + 1);
                    }
                }
                else
                {
                    fb_blocked_health[p] = 0;
                }
                fb_note_damage(p, e, cur_health);
                fb_set_player_health(e, maxhp);
                fb_seen_health[p] = maxhp;
            }
        }
    }

    if (fb_cheat_credits && !noshare)
    {
        if (credits > fb_high_credits_global)
            fb_high_credits_global = credits;
        if (fb_high_credits_global < CONTINUES)
            fb_high_credits_global = CONTINUES;
        if (fb_high_credits_global < 0)
            fb_high_credits_global = 0;
        if (fb_high_credits_global > 9999)
            fb_high_credits_global = 9999;
        if (credits < fb_high_credits_global)
            credits = fb_high_credits_global;
    }

    if (fb_cheat_onehit && ent_list)
    {
        int alive = 0, at_one = 0;
        for (i = 0; i < ent_max; i++)
        {
            entity *e = ent_list[i];
            if (!e || !e->exists)
                continue;
            if ((e->modeldata.type & TYPE_ENEMY) && !(e->modeldata.type & TYPE_PLAYER))
            {
                alive++;
                if (fb_player_health(e) <= 1)
                    at_one++;
                fb_set_enemy_one_hit(e);
            }
        }
        if (alive < fb_onehit_alive)
            fb_onehit_kills += fb_onehit_alive - alive;
        fb_onehit_alive = alive;
        fb_enemies_at_one = at_one;
    }

    if (fb_cheat_status[0] && (fb_status_tick % 60) == 0)
        fb_cheat_status_write();
}

#endif
