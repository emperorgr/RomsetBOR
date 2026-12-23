/*
 * RomsetBOR - real gameplay test (see gameplay_test.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
#include <process.h>
#define fb_exit_now(code) _exit(code)
#else
#include <unistd.h>
#define fb_exit_now(code) _exit(code)
#endif

#include <SDL.h>

#include "gameplay_test.h"

static char gt_path[1024];
static int gt_seconds = 60;
static int gt_exit_after;
static int gt_started;
static int gt_finished;
static int gt_quit;
static Uint32 gt_start_ticks;
static Uint32 gt_begin_tick;
static Uint32 gt_last_frame_tick;
static Uint32 gt_gameplay_ms;
static Uint32 gt_last_gameplay_tick;
static Uint32 gt_fight_start_tick;
static Uint32 gt_first_fight_ms;
static int gt_reached_level;
static int gt_real_fight;
static int gt_training_seen;
static int gt_in_fight;
static int gt_fight_run;
static int gt_load_ok;
static int gt_fail;
static int gt_crash;
static int gt_black;
static int gt_frozen;
static int gt_returned_menu;
static int gt_entities_max;
static int gt_frames;
static int gt_gameplay_frames;
static char gt_failure[300];
static char gt_stage[260];
static char gt_last_stage[260];
static int gt_last_state;
static int gt_ready;
static uint32_t gt_last_hash;
static int gt_same_hash;
static Uint32 gt_black_ms;
static SDL_TimerID gt_timer = 0;
static int gt_stop_after_fight_enabled;
static int gt_stop_after_fight_ms;
static int gt_extra_seconds;
static int gt_exploring;
static fb_capture_info gt_last_info;
static fb_capture_info gt_last_playable_info;
static int gt_have_last_playable;

static void set_failure(const char *text)
{
    if (!gt_fail)
    {
        gt_fail = 1;
        snprintf(gt_failure, sizeof(gt_failure), "%s", text ? text : "gameplay failed");
    }
}

static void json_escape(FILE *f, const char *text)
{
    fputc('"', f);
    for (; text && *text; text++)
    {
        unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\')
        {
            fputc('\\', f);
            fputc(c, f);
        }
        else if (c < 0x20)
            fprintf(f, "\\u%04x", c);
        else
            fputc(c, f);
    }
    fputc('"', f);
}

static void write_result(void)
{
    FILE *f;
    const char *tag;
    double seconds;
    int tutorial_only;
    long long first_fight_ms;

    if (!gt_path[0] || gt_finished)
        return;
    gt_finished = 1;
    seconds = gt_gameplay_ms / 1000.0;
    tutorial_only = gt_training_seen && !gt_real_fight;
    first_fight_ms = gt_real_fight ? (long long)gt_first_fight_ms : -1;

    if (!gt_real_fight && !gt_crash && !gt_failure[0])
    {
        if (tutorial_only)
            snprintf(gt_failure, sizeof(gt_failure),
                     "tutorial/training stage only (no real fight)");
        else if (gt_have_last_playable && gt_last_playable_info.level_name[0])
        {
            const fb_capture_info *li = &gt_last_playable_info;
            if (!li->player_spawned)
                snprintf(gt_failure, sizeof(gt_failure),
                         "no player entity in level '%s'", li->level_name);
            else if (!li->player_controllable)
                snprintf(gt_failure, sizeof(gt_failure),
                         "player is not controllable in level '%s'", li->level_name);
            else if (!li->hud_visible)
                snprintf(gt_failure, sizeof(gt_failure),
                         "HUD/life bar not visible in level '%s'", li->level_name);
            else if (!li->input_response)
                snprintf(gt_failure, sizeof(gt_failure),
                         "player did not respond to input in level '%s'", li->level_name);
            else if (li->enemies_onscreen < 1 && li->enemies_inert > 0)
                snprintf(gt_failure, sizeof(gt_failure),
                         "only inert enemies (cannot move or attack) in level '%s'",
                         li->level_name);
            else if (li->enemies_onscreen < 1)
                snprintf(gt_failure, sizeof(gt_failure),
                         "no visible live enemy on screen in level '%s' (%d alive, %d visible)",
                         li->level_name, li->enemies_alive, li->enemies_visible);
            else
                snprintf(gt_failure, sizeof(gt_failure),
                         "real fight was not sustained in level '%s'", li->level_name);
        }
        else if (gt_last_info.level_intro)
            snprintf(gt_failure, sizeof(gt_failure),
                     "stuck in intro/cutscene level '%s' (no gameplay)",
                     gt_last_info.level_name);
        else if (gt_last_info.level_menu)
            snprintf(gt_failure, sizeof(gt_failure),
                     "stuck at menu/title/select level '%s' (no gameplay)",
                     gt_last_info.level_name);
        else if (gt_last_info.level_worldmap)
            snprintf(gt_failure, sizeof(gt_failure),
                     "stuck on world map/mission select level '%s' (no gameplay)",
                     gt_last_info.level_name);
        else if (gt_last_state == 3)
            snprintf(gt_failure, sizeof(gt_failure), "no visible enemy/fight in gameplay level");
        else if (gt_last_state == 2)
            snprintf(gt_failure, sizeof(gt_failure), "stuck at character select (no gameplay)");
        else if (gt_last_state == 5)
            snprintf(gt_failure, sizeof(gt_failure), "stuck at the start menu (no gameplay)");
        else if (gt_last_state == 4)
            snprintf(gt_failure, sizeof(gt_failure), "game-over screen before gameplay");
        else if (gt_last_state == 1)
            snprintf(gt_failure, sizeof(gt_failure), "stuck at the title/menu (no gameplay)");
        else
            snprintf(gt_failure, sizeof(gt_failure), "did not reach gameplay");
    }
    if (!gt_load_ok)
        tag = gt_crash ? "Crash" : "Did not load";
    else if (gt_crash)
        tag = "Loads, fails in gameplay";
    else if (gt_real_fight)
        /* Real fight confirmed by the strict predicate for >= 1 s.  The exact
         * fight duration and time_to_first_fight_ms are reported separately;
         * the old 30 s bar rejected games whose real fight started late. */
        tag = "Gameplay OK";
    else
        tag = "Loads, gameplay not verified";

    f = fopen(gt_path, "wb");
    if (!f)
        return;
    fputs("{\"type\":\"gameplay\",\"tag\":", f);
    json_escape(f, tag);
    fprintf(f, ",\"load_ok\":%s,\"reached_level\":%s,\"real_fight\":%s,\"reached_gameplay\":%s",
            gt_load_ok ? "true" : "false", gt_reached_level ? "true" : "false",
            gt_real_fight ? "true" : "false", gt_real_fight ? "true" : "false");
    fprintf(f, ",\"gameplay_seconds\":%.2f,\"time_to_first_fight_ms\":%lld",
            seconds, first_fight_ms);
    fprintf(f, ",\"training_only\":%s,\"tutorial_seen\":%s",
            tutorial_only ? "true" : "false", gt_training_seen ? "true" : "false");
    fprintf(f, ",\"stage\":");
    json_escape(f, gt_stage[0] ? gt_stage : gt_last_stage);
    fputs(",\"failure\":", f);
    json_escape(f, gt_failure);
    fprintf(f, ",\"black\":%s,\"frozen\":%s,\"returned_menu\":%s,\"crash\":%s",
            gt_black ? "true" : "false", gt_frozen ? "true" : "false",
            gt_returned_menu ? "true" : "false", gt_crash ? "true" : "false");
    fprintf(f, ",\"entities_max\":%d,\"frames\":%d,\"gameplay_frames\":%d}\n",
            gt_entities_max, gt_frames, gt_gameplay_frames);
    fclose(f);
    fprintf(stderr, "ROMBOR_GAMEPLAY_JSON {\"tag\":\"%s\",\"seconds\":%.2f,\"first_fight_ms\":%lld,\"tutorial_only\":%s,\"stage\":\"%s\",\"failure\":\"%s\"}\n",
            tag, seconds, first_fight_ms, tutorial_only ? "true" : "false",
            gt_stage[0] ? gt_stage : gt_last_stage, gt_failure);
    if (gt_exit_after)
        gt_quit = 1;
}

static uint32_t frame_hash(const unsigned int *fb, int width, int height, unsigned *mean_out)
{
    uint32_t hash = 2166136261u;
    unsigned long long sum = 0;
    int x, y, count = 0;

    if (!fb || width <= 0 || height <= 0)
    {
        if (mean_out) *mean_out = 0;
        return 0;
    }
    for (y = 0; y < height; y += (height / 36) + 1)
    {
        for (x = 0; x < width; x += (width / 64) + 1)
        {
            uint32_t p = fb[(size_t)y * width + x];
            unsigned r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
            unsigned luma = (r * 77 + g * 150 + b * 29) >> 8;
            hash = (hash ^ (p + (uint32_t)x * 31u + (uint32_t)y)) * 16777619u;
            sum += luma;
            count++;
        }
    }
    if (mean_out) *mean_out = count ? (unsigned)(sum / count) : 0;
    return hash;
}

static Uint32 watchdog(Uint32 interval, void *param)
{
    Uint32 now;
    (void)param;
    if (gt_finished || gt_quit)
        return interval;
    now = SDL_GetTicks();
    if (!gt_started)
    {
        if (now - gt_begin_tick >= 3600000)
        {
            snprintf(gt_failure, sizeof(gt_failure), "no frames for 60 min");
            gt_fail = 1;
            write_result();
            fb_exit_now(2);
        }
        return interval;
    }
    if (now - gt_last_frame_tick >= 60000)
    {
        snprintf(gt_failure, sizeof(gt_failure), "no frames for 60 s");
        gt_fail = 1;
        write_result();
        fb_exit_now(2);
    }
    return interval;
}

int gameplay_test_begin(const char *path, int seconds, int exit_after)
{
    memset(gt_path, 0, sizeof(gt_path));
    memset(gt_failure, 0, sizeof(gt_failure));
    memset(gt_stage, 0, sizeof(gt_stage));
    memset(gt_last_stage, 0, sizeof(gt_last_stage));
    memset(&gt_last_info, 0, sizeof(gt_last_info));
    memset(&gt_last_playable_info, 0, sizeof(gt_last_playable_info));
    gt_seconds = seconds > 0 ? seconds : 60;
    gt_exploring = 0;
    gt_exit_after = exit_after ? 1 : 0;
    gt_started = gt_finished = gt_quit = 0;
    gt_reached_level = gt_real_fight = gt_training_seen = 0;
    gt_in_fight = gt_fight_run = gt_have_last_playable = 0;
    gt_load_ok = gt_fail = gt_crash = 0;
    gt_black = gt_frozen = gt_returned_menu = 0;
    gt_entities_max = gt_frames = gt_gameplay_frames = 0;
    gt_gameplay_ms = 0;
    gt_fight_start_tick = 0;
    gt_first_fight_ms = 0;
    gt_same_hash = 0;
    gt_black_ms = 0;
    gt_last_hash = 0;
    gt_last_state = 0;
    gt_ready = 0;
    gt_begin_tick = SDL_GetTicks();
    gt_last_frame_tick = gt_begin_tick;
    gt_start_ticks = gt_begin_tick;
    if (path && path[0])
        snprintf(gt_path, sizeof(gt_path), "%s", path);
    gt_timer = SDL_AddTimer(500, watchdog, NULL);
    return gt_path[0] != 0;
}

int gameplay_test_active(void) { return gt_path[0] && !gt_finished; }
int gameplay_test_should_quit(void) { return gt_quit; }
int gameplay_test_finished(void) { return gt_finished; }

void gameplay_test_set_stop_after_fight_ms(int ms)
{
    if (ms < 0)
    {
        gt_stop_after_fight_enabled = 0;
        gt_stop_after_fight_ms = 0;
    }
    else
    {
        gt_stop_after_fight_enabled = 1;
        gt_stop_after_fight_ms = ms;
    }
}

void gameplay_test_set_extra_seconds(int seconds)
{
    gt_extra_seconds = seconds > 0 ? seconds : 0;
}

void gameplay_test_set_exploring(void)
{
    gt_exploring = 1;
}

void gameplay_test_engine_ready(void)
{
    if (gt_ready || !gameplay_test_active())
        return;
    gt_ready = 1;
    gt_start_ticks = SDL_GetTicks();
    gt_last_gameplay_tick = 0;
}

void gameplay_test_log(const char *line)
{
    const char *p;
    if (!line)
        return;
    p = strstr(line, "Level Loaded:");
    if (p)
    {
        const char *q = strchr(p, '\'');
        if (q)
        {
            size_t n = 0;
            q++;
            while (q[n] && q[n] != '\'' && n + 1 < sizeof(gt_last_stage))
                n++;
            memcpy(gt_last_stage, q, n);
            gt_last_stage[n] = 0;
            snprintf(gt_stage, sizeof(gt_stage), "%s", gt_last_stage);
        }
    }
}

void gameplay_test_frame(int state, int entities, const unsigned int *fb, int width, int height,
                         const fb_capture_info *info)
{
    Uint32 now;
    unsigned mean = 0;
    uint32_t hash;
    fb_capture_info fallback;
    int limit;

    if (!gameplay_test_active())
        return;
    if (!info)
    {
        memset(&fallback, 0, sizeof(fallback));
        fallback.state = state;
        fallback.entities = entities;
        fallback.level_loaded = (state == 3);
        fallback.level_playable = (state == 3);
        fallback.level_normal = (state == 3);
        fallback.player_spawned = (state == 3 && entities > 0);
        fallback.player_controllable = fallback.player_spawned;
        fallback.hud_visible = fallback.player_spawned;
        fallback.input_response = 1;
        fallback.enemies_alive = entities > 1 ? entities - 1 : 0;
        fallback.enemies_visible = fallback.enemies_alive;
        fallback.enemies_onscreen = fallback.enemies_alive;
        fallback.in_gameplay_level = fallback.level_playable && fallback.player_spawned;
        fallback.real_fight = fallback.in_gameplay_level && fallback.enemies_onscreen > 0;
        fallback.gameplay_ready = fallback.real_fight;
        info = &fallback;
    }
    now = SDL_GetTicks();
    gt_last_frame_tick = now;
    gt_last_state = state;
    gt_last_info = *info;
    gt_frames++;
    if (!gt_started)
    {
        gt_started = 1;
        gt_start_ticks = now;
        gt_last_gameplay_tick = now;
    }
    if (!gt_ready)
        return;
    if (!gt_load_ok && gt_frames > 2)
        gt_load_ok = 1;

    if (info->level_name[0] &&
        strcmp(gt_stage, info->level_name) != 0)
        snprintf(gt_stage, sizeof(gt_stage), "%s", info->level_name);

    if (info->level_playable && info->level_loaded)
    {
        if (!gt_reached_level)
            gt_reached_level = 1;
        if (state == 3)
        {
            gt_last_playable_info = *info;
            gt_have_last_playable = 1;
        }
    }
    if (info->level_training && info->level_loaded)
        gt_training_seen = 1;
    if (entities > gt_entities_max)
        gt_entities_max = entities;

    if (info->real_fight)
    {
        Uint32 delta;
        if (!gt_in_fight)
        {
            gt_in_fight = 1;
            gt_fight_run = 0;
            gt_fight_start_tick = now;
            gt_last_gameplay_tick = now;
        }
        gt_fight_run++;
        delta = now - gt_last_gameplay_tick;
        if (delta > 250) delta = 250;
        gt_gameplay_ms += delta;
        gt_last_gameplay_tick = now;
        gt_gameplay_frames++;
        if (gt_fight_run >= 60 && !gt_real_fight)
        {
            gt_real_fight = 1;
            gt_first_fight_ms = gt_fight_start_tick - gt_begin_tick;
        }

        hash = frame_hash(fb, width, height, &mean);
        if (mean < 3)
        {
            gt_black_ms += 16;
            if (gt_black_ms >= 10000)
            {
                gt_black = 1;
                set_failure("black screen during gameplay");
            }
        }
        else
            gt_black_ms = 0;
        if (hash && hash == gt_last_hash)
        {
            gt_same_hash++;
            if (gt_same_hash >= 1200)
            {
                gt_frozen = 1;
                set_failure("frozen screen for 20 s");
            }
        }
        else
            gt_same_hash = 0;
        gt_last_hash = hash;
    }
    else
    {
        gt_in_fight = 0;
        gt_fight_run = 0;
        gt_last_gameplay_tick = 0;
        if (gt_real_fight && (state == 1 || state == 2))
        {
            if (gt_gameplay_ms < 5000)
            {
                gt_returned_menu = 1;
                set_failure("returned to the menu right after the fight started");
            }
        }
        if (state == 4 && gt_real_fight && gt_gameplay_ms < 5000)
            set_failure("game over right after the fight started");
    }

    limit = gt_seconds + (gt_exploring ? gt_extra_seconds : 0);
    if ((int)((now - gt_start_ticks) / 1000) >= limit &&
        (gt_reached_level || gt_real_fight ||
         (int)((now - gt_start_ticks) / 1000) >= limit + 30))
        write_result();
    if (gt_stop_after_fight_enabled && gt_real_fight &&
        gt_gameplay_ms >= (Uint32)gt_stop_after_fight_ms)
        write_result();
}

void gameplay_test_engine_exit(int status)
{
    if (!gameplay_test_active())
        return;
    if (status != 0)
    {
        char text[80];
        gt_crash = 1;
        snprintf(text, sizeof(text), "engine exited with status %d", status);
        set_failure(text);
    }
    write_result();
}

void gameplay_test_end(const char *reason)
{
    if (!gameplay_test_active())
        return;
    if (reason && reason[0])
        set_failure(reason);
    write_result();
    if (gt_timer)
    {
        SDL_RemoveTimer(gt_timer);
        gt_timer = 0;
    }
}
