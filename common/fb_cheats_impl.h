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
extern s_player player[MAX_PLAYERS];
#if OB_ENGINE_NUM == 8025
extern uint64_t models_cached;
#else
extern unsigned int models_cached;
#endif
#if OB_ENGINE_NUM >= 7555
extern s_global_config global_config;
#else
extern int livescheat;
extern int creditscheat;
extern int healthcheat;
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
static int fb_unlock_reported;
static unsigned int fb_unlock_scanned;
static int fb_select_reported;

/* Make every playable model selectable, including models flagged secret and
 * models the select file did not list. Only TYPE_PLAYER models are touched. */
void fb_unlock_secrets_apply(void)
{
    unsigned int i;

    if (!fb_unlock_secrets)
        return;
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
                if (!cm)
                    cm = fb_load_cache_index((unsigned int)ci, "start-as");
                if (!cm || cm->type != TYPE_PLAYER || !fb_model_has_idle(cm))
                    continue;
                strncpy(skip0, cm->name, (size_t)skip_size - 1);
                skip0[skip_size - 1] = 0;
                snprintf(fb_start_as, sizeof(fb_start_as), "%s", cm->name);
                ob_json_escape(skip0, escaped, sizeof(escaped), OB_JSON_PLAIN);
                writeToLogFile("start-as random: seed %u chose '%s'\n", seed, cm->name);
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
            if (fb_cache_entry_is_player(i))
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
    fprintf(f, "],\"enemies\":%d,\"enemies_at_one\":%d,\"onehit_kills\":%d}\n",
            fb_onehit_alive, fb_enemies_at_one, fb_onehit_kills);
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

/* Applied at the start of update_ents(): before the engine/scripts process a
 * frame, so a script that lowers lives/health is overwritten on the next one. */
void fb_cheats_apply(void)
{
    int p;
    int i;
    int any = fb_cheat_lives || fb_cheat_credits || fb_cheat_health || fb_cheat_onehit;

    fb_status_tick++;
    if (fb_unlock_secrets)
        fb_unlock_secrets_apply();
    if (fb_force_gameover_ptr && *fb_force_gameover_ptr)
    {
        *fb_force_gameover_ptr = 0;
        fb_force_gameover_apply();
    }
    if (!any)
    {
        if (fb_cheat_status[0] && (fb_status_tick % 60) == 0)
            fb_cheat_status_write();
        return;
    }

#if OB_ENGINE_NUM >= 7555
    if (fb_cheat_lives)
        global_config.cheats |= CHEAT_OPTIONS_LIVES_ACTIVE;
    if (fb_cheat_credits)
        global_config.cheats |= CHEAT_OPTIONS_CREDITS_ACTIVE;
    if (fb_cheat_health)
        global_config.cheats |= CHEAT_OPTIONS_HEALTH_ACTIVE;
#else
    if (fb_cheat_lives)
        livescheat = 1;
    if (fb_cheat_credits)
        creditscheat = 1;
    if (fb_cheat_health)
        healthcheat = 1;
#endif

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
