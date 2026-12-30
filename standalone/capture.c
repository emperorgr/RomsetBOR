/*
 * FartsBOR - screenshot candidates and capture.json writer.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "capture.h"
#include "image_io.h"
#include "../common/ob_json.h"

typedef struct
{
    int state;
    uint32_t *argb;
    int w, h;
    double score;
    int frame_no;
    int entities;
    int present;
    double last_diff;
    unsigned char last_luma[64];
    int last_luma_count;
    /* Consecutive usable frames whose picture barely changed. A title shot is only
     * kept after about one second of a stable, drawn background. */
    int stable_frames;
    int enemies_onscreen;
    char level_name[128];
    char reason[256];
} cap_shot;

static char g_dir[1024];
static char g_engine[64] = "-";
static int g_post_shader;
static unsigned g_request_mask;
static char g_failure[6][256];
static cap_shot g_shot[6];
static int g_first_fight_ms = -1;
static int g_tutorial_seen;
static int g_training_only;

static const char *state_name(int state)
{
    switch (state)
    {
    case CAP_STATE_TITLE: return "title";
    case CAP_STATE_SELECT: return "select";
    case CAP_STATE_GAMEPLAY: return "gameplay";
    case CAP_STATE_GAMEOVER: return "gameover";
    case CAP_STATE_STAGE: return "stage";
    default: return "unknown";
    }
}

static void make_dir(const char *path)
{
    char buf[1024];
    if (!path || !path[0])
        return;
#ifdef _WIN32
    size_t i, n;
    snprintf(buf, sizeof(buf), "%s", path);
    n = strlen(buf);
    for (i = 1; i < n; i++)
    {
        if ((buf[i] == '/' || buf[i] == '\\') && buf[i - 1] != ':')
        {
            char save = buf[i];
            buf[i] = 0;
            _mkdir(buf);
            buf[i] = save;
        }
    }
    _mkdir(buf);
#else
    snprintf(buf, sizeof(buf), "%s", path);
    mkdir(buf, 0777);
#endif
}

int capture_init(const char *dir, int post_shader)
{
    int i;
    snprintf(g_dir, sizeof(g_dir), "%s", dir && dir[0] ? dir : "captures");
    g_post_shader = post_shader ? 1 : 0;
    make_dir(g_dir);
    for (i = 0; i < 6; i++)
    {
        memset(&g_shot[i], 0, sizeof(g_shot[i]));
        g_shot[i].state = i;
    }
    return 1;
}

void capture_set_engine(const char *engine_id)
{
    snprintf(g_engine, sizeof(g_engine), "%s", engine_id ? engine_id : "-");
}

void capture_set_request_mask(unsigned mask)
{
    g_request_mask = mask;
}

void capture_record_failure(int state, const char *reason)
{
    if (state < 0 || state >= 6)
        return;
    if (g_failure[state][0])
        return;
    snprintf(g_failure[state], sizeof(g_failure[state]), "%s",
             reason && reason[0] ? reason : "not captured");
}

void capture_set_gameplay_stats(int first_fight_ms, int tutorial_seen, int training_only)
{
    g_first_fight_ms = first_fight_ms;
    g_tutorial_seen = tutorial_seen ? 1 : 0;
    g_training_only = training_only ? 1 : 0;
}

const char *capture_dir(void)
{
    return g_dir;
}

int capture_dir_ok(void)
{
    return g_dir[0] != 0;
}

int capture_post_shader(void)
{
    return g_post_shader;
}

static unsigned char luma_of(uint32_t p)
{
    unsigned r = (p >> 16) & 0xFF;
    unsigned g = (p >> 8) & 0xFF;
    unsigned b = p & 0xFF;
    return (unsigned char)((r * 77 + g * 150 + b * 29) >> 8);
}

static int frame_stats(const uint32_t *argb, int w, int h, double *variance,
                       int *unique, double *mean, double *near_black)
{
    size_t n = (size_t)w * h;
    size_t step = 1, i;
    double sum = 0.0, sum2 = 0.0;
    unsigned char hist[32];
    int count = 0;
    int dark = 0;

    if (!argb || n == 0)
        return 0;
    memset(hist, 0, sizeof(hist));
    step = n > 200000 ? n / 200000 : 1;
    for (i = 0; i < n; i += step)
    {
        unsigned char l = luma_of(argb[i]);
        sum += l;
        sum2 += (double)l * l;
        hist[l >> 3]++;
        if (l < 16)
            dark++;
        count++;
    }
    if (!count)
        return 0;
    mean[0] = sum / count;
    variance[0] = sum2 / count - mean[0] * mean[0];
    if (variance[0] < 0)
        variance[0] = 0;
    unique[0] = 0;
    for (i = 0; i < 32; i++)
        if (hist[i])
            unique[0]++;
    if (near_black)
        near_black[0] = (double)dark / count;
    return 1;
}

static double diff_against_last(cap_shot *s, const uint32_t *argb, int w, int h)
{
    size_t n = (size_t)w * h;
    size_t step = n > 4096 ? n / 4096 : 1;
    size_t i, k = 0, count = 0;
    double diff = 0.0;
    unsigned char luma[64];

    for (i = 0; i < n && k < sizeof(luma); i += step, k++)
    {
        luma[k] = luma_of(argb[i]);
        if (k < (size_t)s->last_luma_count)
            diff += abs((int)luma[k] - (int)s->last_luma[k]);
        count++;
    }
    memcpy(s->last_luma, luma, k);
    s->last_luma_count = (int)k;
    if (s->last_diff < 0)
        s->last_diff = 0;
    return count ? diff / count : 0.0;
}

int capture_consider_meta(int state, const uint32_t *argb, int width, int height,
                          int frame_no, int entity_count, int enemies_onscreen,
                          const char *level_name)
{
    double variance, mean, diff, near_black;
    int unique;
    double score;
    int needed;
    cap_shot *s;

    if (state < 0 || state >= 6 || !argb || width <= 0 || height <= 0)
        return 0;
    s = &g_shot[state];
    if (!frame_stats(argb, width, height, &variance, &unique, &mean, &near_black))
        return 0;
    /* Reject black, near-uniform, washed-out and loading/fade-like frames. A title
     * background that is >=90% near-black is not "drawn yet": wait for the real
     * background, then fall back to the pak/LaunchBox art if it never arrives.
     * Game-over screens are usually a dark background with bright text, so they
     * accept the high dark ratio as long as there is real contrast (variance,
     * unique luma levels and mean checks above still reject blank/fade frames). */
    if (variance < 20.0 || unique < 3 || mean > 250.0 ||
        (mean < 3.0 && variance < 60.0) ||
        (state != CAP_STATE_GAMEOVER && near_black >= 0.90))
    {
        static int reject_log[6];
        s->stable_frames = 0;
        if (reject_log[state] < 3)
        {
            reject_log[state]++;
            fprintf(stderr,
                    "capture: reject state %d mean=%.1f var=%.1f unique=%d dark=%.0f%%\n",
                    state, mean, variance, unique, near_black * 100.0);
        }
        return 0;
    }
    diff = diff_against_last(s, argb, width, height);
    /* Non-gameplay screens must have stopped changing for roughly a second
     * (offers arrive every 12 frames, so 5 good frames are ~1 s; short stage
     * menus need 3). Gameplay is dynamic: its window + score pick the best
     * stable-looking frame and frame_stats rejects fades/blank/one-colour. */
    if (state != CAP_STATE_GAMEPLAY)
    {
        if (diff <= 12.0)
            s->stable_frames++;
        else
            s->stable_frames = 0;
        needed = state == CAP_STATE_STAGE ? 3 : 5;
        if (s->stable_frames < needed)
            return 0;
    }
    score = variance + unique * 12.0 + entity_count * 45.0;
    if (enemies_onscreen > 0)
        score += enemies_onscreen * 80.0;
    if (diff > 0.5)
        score += diff > 40.0 ? 20.0 : diff;
    if (s->present && score <= s->score)
        return 0;
    {
        uint32_t *copy = (uint32_t *)malloc((size_t)width * height * sizeof(uint32_t));
        if (!copy)
            return 0;
        memcpy(copy, argb, (size_t)width * height * sizeof(uint32_t));
        free(s->argb);
        s->argb = copy;
    }
    s->w = width;
    s->h = height;
    s->score = score;
    s->frame_no = frame_no;
    s->entities = entity_count;
    s->enemies_onscreen = enemies_onscreen;
    snprintf(s->level_name, sizeof(s->level_name), "%s", level_name ? level_name : "");
    if (state == CAP_STATE_GAMEPLAY)
        snprintf(s->reason, sizeof(s->reason), "%d enem%s on screen (%d entities), level '%s'",
                 enemies_onscreen > 0 ? enemies_onscreen : 0,
                 enemies_onscreen == 1 ? "y" : "ies", entity_count,
                 level_name && level_name[0] ? level_name : "unknown");
    else
        snprintf(s->reason, sizeof(s->reason), "%s screen stable frame (%d entities)",
                 state_name(state), entity_count);
    s->present = 1;
    s->last_diff = diff;
    return 1;
}

int capture_consider(int state, const uint32_t *argb, int width, int height,
                     int frame_no, int entity_count)
{
    return capture_consider_meta(state, argb, width, height, frame_no,
                                entity_count, entity_count > 1 ? entity_count - 1 : 0, "");
}

int capture_has(int state)
{
    if (state < 0 || state >= 6)
        return 0;
    return g_shot[state].present;
}

/* Forget the previous-frame luma and stability window for a state (used before
 * a forced game-over transition so its offers start from a clean window). */
void capture_reset_stability(int state)
{
    if (state < 0 || state >= 6)
        return;
    g_shot[state].stable_frames = 0;
    g_shot[state].last_luma_count = 0;
    g_shot[state].last_diff = 0.0;
}

static int save_shot(const cap_shot *s)
{
    char path[1200];
    unsigned char *rgba;
    size_t n, i;
    int ok;
    if (!s->present || !s->argb || s->w <= 0 || s->h <= 0)
        return 0;
    n = (size_t)s->w * s->h;
    rgba = (unsigned char *)malloc(n * 4);
    if (!rgba)
        return 0;
    for (i = 0; i < n; i++)
    {
        uint32_t p = s->argb[i];
        rgba[i * 4 + 0] = (unsigned char)((p >> 16) & 0xFF);
        rgba[i * 4 + 1] = (unsigned char)((p >> 8) & 0xFF);
        rgba[i * 4 + 2] = (unsigned char)(p & 0xFF);
        rgba[i * 4 + 3] = 255;
    }
    snprintf(path, sizeof(path), "%s/%s.png", g_dir, state_name(s->state));
    ok = fb_save_png_rgba(path, rgba, s->w, s->h);
    free(rgba);
    return ok;
}

static void json_string(FILE *f, const char *s)
{
    ob_json_write(f, s, OB_JSON_PLAIN);
}

int capture_save_rejected(const uint32_t *argb, int width, int height)
{
    char path[1200];
    unsigned char *rgba;
    size_t n, i;
    int ok;
    if (!argb || width <= 0 || height <= 0)
        return 0;
    n = (size_t)width * height;
    rgba = (unsigned char *)malloc(n * 4);
    if (!rgba)
        return 0;
    for (i = 0; i < n; i++)
    {
        uint32_t p = argb[i];
        rgba[i * 4 + 0] = (unsigned char)((p >> 16) & 0xFF);
        rgba[i * 4 + 1] = (unsigned char)((p >> 8) & 0xFF);
        rgba[i * 4 + 2] = (unsigned char)(p & 0xFF);
        rgba[i * 4 + 3] = 255;
    }
    snprintf(path, sizeof(path), "%s/gameplay_rejected.png", g_dir);
    ok = fb_save_png_rgba(path, rgba, width, height);
    free(rgba);
    return ok;
}

int capture_save_all(void)
{
    char path[1200];
    FILE *f;
    int i, written = 0, first = 1;

    for (i = 0; i < 6; i++)
        written += save_shot(&g_shot[i]);
    snprintf(path, sizeof(path), "%s/capture.json", g_dir);
    f = fopen(path, "wb");
    if (!f)
        return written;
    fprintf(f, "[\n");
    for (i = 0; i < 6; i++)
    {
        cap_shot *s = &g_shot[i];
        int requested = (g_request_mask & (1u << i)) != 0;
        if (!s->present && !requested && !g_failure[i][0])
            continue;
        if (!first)
            fprintf(f, ",\n");
        first = 0;
        fprintf(f, "  {\"state\":");
        json_string(f, state_name(i));
        if (s->present)
        {
            char file[128];
            fprintf(f, ",\"file\":");
            snprintf(file, sizeof(file), "%s.png", state_name(i));
            json_string(f, file);
            fprintf(f, ",\"frame\":%d,\"score\":%.1f,\"entities\":%d,\"width\":%d,\"height\":%d,\"engine\":",
                    s->frame_no, s->score, s->entities, s->w, s->h);
            json_string(f, g_engine);
            fprintf(f, ",\"accepted\":true,\"status\":\"accepted\",\"reason\":");
            json_string(f, s->reason);
            fprintf(f, ",\"accepted_reason\":");
            json_string(f, s->reason);
            if (i == CAP_STATE_GAMEPLAY)
            {
                fprintf(f, ",\"enemies\":%d,\"enemies_onscreen\":%d,\"level\":",
                        s->enemies_onscreen, s->enemies_onscreen);
                json_string(f, s->level_name);
                fprintf(f, ",\"level_name\":");
                json_string(f, s->level_name);
                fprintf(f, ",\"time_to_first_fight_ms\":%d,\"tutorial_seen\":%s,\"training_only\":%s",
                        g_first_fight_ms, g_tutorial_seen ? "true" : "false",
                        g_training_only ? "true" : "false");
            }
            fprintf(f, "}");
        }
        else
        {
            const char *why = g_failure[i][0] ? g_failure[i] : "not captured (timed out)";
            fprintf(f, ",\"file\":null,\"engine\":");
            json_string(f, g_engine);
            fprintf(f, ",\"accepted\":false,\"status\":\"rejected\",\"reason\":");
            json_string(f, why);
            fprintf(f, ",\"failure_reason\":");
            json_string(f, why);
            fprintf(f, ",\"failure\":");
            json_string(f, why);
            fprintf(f, "}");
        }
    }
    fprintf(f, "\n]\n");
    fclose(f);
    fprintf(stderr, "capture: wrote %d image(s) and capture.json in %s\n", written, g_dir);
    return written;
}

int capture_save_manual(const uint32_t *argb, int width, int height,
                        const char *engine)
{
    time_t now = time(NULL);
    struct tm tmv;
    char path[1200];
    unsigned char *rgba;
    size_t n, i;
    int ok;

    if (!argb || width <= 0 || height <= 0)
        return 0;
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    snprintf(path, sizeof(path), "%s/screenshot-%04d%02d%02d-%02d%02d%02d.png",
             g_dir, tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    {
        int dup = 1;
        struct stat st;
        while (stat(path, &st) == 0 && dup < 1000)
        {
            dup++;
            snprintf(path, sizeof(path),
                     "%s/screenshot-%04d%02d%02d-%02d%02d%02d-%d.png",
                     g_dir, tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                     tmv.tm_hour, tmv.tm_min, tmv.tm_sec, dup);
        }
    }
    n = (size_t)width * height;
    rgba = (unsigned char *)malloc(n * 4);
    if (!rgba)
        return 0;
    for (i = 0; i < n; i++)
    {
        uint32_t p = argb[i];
        rgba[i * 4 + 0] = (unsigned char)((p >> 16) & 0xFF);
        rgba[i * 4 + 1] = (unsigned char)((p >> 8) & 0xFF);
        rgba[i * 4 + 2] = (unsigned char)(p & 0xFF);
        rgba[i * 4 + 3] = 255;
    }
    ok = fb_save_png_rgba(path, rgba, width, height);
    free(rgba);
    if (ok)
        fprintf(stderr, "capture: %s (%s, %dx%d)\n", path,
                engine ? engine : g_engine, width, height);
    else
        fprintf(stderr, "capture: cannot write %s\n", path);
    return ok;
}

void capture_shutdown(void)
{
    int i;
    for (i = 0; i < 6; i++)
    {
        free(g_shot[i].argb);
        memset(&g_shot[i], 0, sizeof(g_shot[i]));
    }
}
