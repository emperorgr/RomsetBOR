/*
 * Headless libretro host for testing RomsetBOR's save states.
 *
 *   lr_state_host <core> <game> <savedir> <engine|auto> <op>...
 *
 * ops:  run=N        run N frames
 *       hash=N       run N frames, print "H <counter> <video> <audio>" each
 *       save=FILE    retro_serialize into FILE (FILE.pos remembers the counter)
 *       load=FILE    retro_unserialize FILE
 *       rounds=N     N times: run 3 frames, save, run 3, load (in memory)
 *       size         print retro_serialize_size
 *       small=N      retro_serialize into a buffer of only N bytes
 *       context=N    answer GET_SAVESTATE_CONTEXT with N from now on
 *       saveevery=N  run N frames, saving after each (what rewind does)
 *       maps=FILE    copy /proc/self/maps (Linux)
 *       code=N       run N frames, print "C <counter> <a> <b> <crossings>
 *                    <samples>": the frame numbers read from the test videos'
 *                    block codes (-1: none) and the left channel's zero
 *                    crossings (for test_webm_states.py)
 *       ppm=FILE     write the current picture
 *       unload       unload the game, deinit and close the core
 *       rm=FILE      delete a file
 *       mv=A,B       rename a file
 *       open=GAME    load the core again and load GAME
 *
 * LRHOST_CORE=<path> loads that core instead. With LRHOST_BLOCK=<hex address> that address is taken before the core is
 * loaded, so the core ends up somewhere else.
 *
 * LRHOST_REALTIME=1 paces frames at 60 per second (video decoders run in real
 * time). LRHOST_PRESS=N presses Start on and off up to counter N (540).
 *
 * Input is a fixed script that depends only on the counter, which a load sets
 * back to what it was at the save: the same frames get the same input again.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define dlopen(p, f) ((void *)LoadLibraryA(p))
#define dlsym(h, n) ((void *)GetProcAddress((HMODULE)(h), (n)))
#define dlerror() "LoadLibrary failed"
#define dlclose(h) FreeLibrary((HMODULE)(h))
#define RTLD_NOW 0
#define RTLD_LOCAL 0
#else
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#include "libretro.h"

static const char *save_dir, *engine_name;
static long counter;
static uint64_t video_hash, audio_hash;
static int context_answer;
static int shutdown_asked;
static long press_until = 540;
static int realtime;
static uint32_t *picture;
static unsigned picture_w, picture_h;
static long crossings, samples;
static int last_sign;

static double now_ms(void)
{
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return 1000.0 * c.QuadPart / f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

static long rss_kb(void)
{
#ifdef __linux__
    long pages = 0, rss = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (f)
    {
        if (fscanf(f, "%ld %ld", &pages, &rss) != 2)
            rss = 0;
        fclose(f);
    }
    return rss * (sysconf(_SC_PAGESIZE) / 1024);
#else
    return 0;
#endif
}

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const unsigned char *c = (const unsigned char *)p;
    while (n--)
        h = (h ^ *c++) * 1099511628211ULL;
    return h;
}

static void core_log(enum retro_log_level level, const char *fmt, ...)
{
    va_list ap;
    (void)level;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

static bool environment(unsigned cmd, void *data)
{
    switch (cmd)
    {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((struct retro_log_callback *)data)->log = core_log;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char **)data = save_dir;
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool *)data = true;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE:
    {
        struct retro_variable *v = (struct retro_variable *)data;
        v->value = NULL;
        if (!strcmp(v->key, "openbor_engine"))
            v->value = engine_name;
        return v->value != NULL;
    }
    case RETRO_ENVIRONMENT_SET_MESSAGE:
        printf("MSG %s\n", ((struct retro_message *)data)->msg);
        return true;
    case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        printf("QUIRKS 0x%x\n", (unsigned)*(uint64_t *)data);
        return true;
    case RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT:
        *(int *)data = context_answer;
        return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
        printf("GEOMETRY %ux%u\n", ((struct retro_game_geometry *)data)->base_width,
               ((struct retro_game_geometry *)data)->base_height);
        return true;
    case RETRO_ENVIRONMENT_SHUTDOWN:
        shutdown_asked = 1;
        return true;
    default:
        return false;
    }
}

static void video(const void *data, unsigned w, unsigned h, size_t pitch)
{
    unsigned y;
    if (!data)
        return; /* the previous picture stays */
    video_hash = fnv(1469598103934665603ULL, &w, sizeof(w));
    video_hash = fnv(video_hash, &h, sizeof(h));
    for (y = 0; y < h; y++)
        video_hash = fnv(video_hash, (const char *)data + y * pitch, w * 4);
    if (w != picture_w || h != picture_h)
    {
        free(picture);
        picture = malloc((size_t)w * h * 4);
        picture_w = w;
        picture_h = h;
    }
    for (y = 0; picture && y < h; y++)
        memcpy(picture + (size_t)y * w, (const char *)data + y * pitch, w * 4);
}

/* The test videos are 480x272 pictures with 12 blocks of 32x32 at x = 16 + 36*i,
 * y = 64: ten bits of the frame number, then always white, always black.
 * (ox, oy, sw) is where such a picture is, in 480x272 screen coordinates. */
static int block_code(int ox, int oy, int sw)
{
    int i, code = 0;
    if (!picture)
        return -1;
    for (i = 0; i < 12; i++)
    {
        double sx = ox + (16 + 36 * i + 16) * sw / 480.0, sy = oy + 80 * sw / 480.0;
        unsigned x = (unsigned)(sx * picture_w / 480.0), y = (unsigned)(sy * picture_h / 272.0);
        uint32_t p = x < picture_w && y < picture_h ? picture[(size_t)y * picture_w + x] : 0;
        int luma = (int)(((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255)) / 3;
        if (luma > 70 && luma < 180)
            return -1;
        if (i < 10)
            code |= (luma >= 180) << i;
        else if ((luma >= 180) != (i == 10))
            return -1;
    }
    return code;
}

static void audio_one(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *data, size_t frames)
{
    size_t i;
    for (i = 0; i < frames; i++)
    {
        int sign = data[2 * i] > 600 ? 1 : data[2 * i] < -600 ? -1 : 0;
        if (sign && last_sign && sign != last_sign)
            crossings++;
        if (sign)
            last_sign = sign;
    }
    samples += (long)frames;
    audio_hash = fnv(audio_hash, data, frames * 4);
    return frames;
}
static void input_poll(void) {}

static int16_t input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
    long c = counter;
    (void)index;
    if (port || device != RETRO_DEVICE_JOYPAD)
        return 0;
    if (c < press_until) /* through logo, title, menu and character select */
        return id == RETRO_DEVICE_ID_JOYPAD_START && c >= 100 && (c - 100) % 60 < 8;
    switch ((c / 47) % 5)
    {
    case 0: if (id == RETRO_DEVICE_ID_JOYPAD_RIGHT) return 1; break;
    case 1: if (id == RETRO_DEVICE_ID_JOYPAD_UP) return 1; break;
    case 2: if (id == RETRO_DEVICE_ID_JOYPAD_LEFT) return 1; break;
    case 3: if (id == RETRO_DEVICE_ID_JOYPAD_DOWN) return 1; break;
    }
    return id == RETRO_DEVICE_ID_JOYPAD_Y && c % 23 < 4;
}

#define CORE_FUNCS(X) X(retro_init) X(retro_deinit) X(retro_set_environment) \
    X(retro_set_video_refresh) X(retro_set_audio_sample) X(retro_set_audio_sample_batch) \
    X(retro_set_input_poll) X(retro_set_input_state) X(retro_load_game) X(retro_unload_game) \
    X(retro_run) X(retro_serialize_size) X(retro_serialize) X(retro_unserialize)
#define DECL(n) static __typeof__(n) *p_##n;
CORE_FUNCS(DECL)

static void *core;
static const char *core_path;

static int open_game(const char *path)
{
    struct retro_game_info info = { path, NULL, 0, NULL };
    core = dlopen(core_path, RTLD_NOW | RTLD_LOCAL);
    if (!core)
    {
        printf("ERR cannot open core: %s\n", dlerror());
        return 0;
    }
#define LOAD(n) p_##n = (__typeof__(n) *)dlsym(core, #n); if (!p_##n) return 0;
    CORE_FUNCS(LOAD)
    p_retro_set_environment(environment);
    p_retro_init();
    p_retro_set_video_refresh(video);
    p_retro_set_audio_sample(audio_one);
    p_retro_set_audio_sample_batch(audio);
    p_retro_set_input_poll(input_poll);
    p_retro_set_input_state(input_state);
    counter = 0;
    shutdown_asked = 0;
    if (!p_retro_load_game(&info))
    {
        printf("ERR load_game failed\n");
        return 0;
    }
    return 1;
}

static void close_game(void)
{
    if (!core)
        return;
    p_retro_unload_game();
    p_retro_deinit();
    dlclose(core);
    core = NULL;
}

static void step(int print)
{
    audio_hash = 1469598103934665603ULL;
    double start = now_ms();
    p_retro_run();
    counter++;
    while (realtime && now_ms() - start < 1000.0 / 60.0)
#ifdef _WIN32
        Sleep(1);
#else
        usleep(1000);
#endif
    if (print)
        printf("H %ld %016llx %016llx\n", counter, (unsigned long long)video_hash,
               (unsigned long long)audio_hash);
}

int main(int argc, char **argv)
{
    int i;
    setvbuf(stdout, NULL, _IOLBF, 1 << 16);
    if (argc < 6)
    {
        fprintf(stderr, "usage: %s core game savedir engine op...\n", argv[0]);
        return 2;
    }
    core_path = getenv("LRHOST_CORE") ? getenv("LRHOST_CORE") : argv[1];
    save_dir = argv[3];
    engine_name = argv[4];
    if (getenv("LRHOST_PRESS"))
        press_until = atol(getenv("LRHOST_PRESS"));
    realtime = getenv("LRHOST_REALTIME") != NULL;
    if (getenv("LRHOST_BLOCK"))
    {
        void *at = (void *)(uintptr_t)strtoull(getenv("LRHOST_BLOCK"), NULL, 16);
#ifdef _WIN32
        printf("BLOCK %s\n", VirtualAlloc(at, 1 << 20, MEM_RESERVE, PAGE_NOACCESS) == at
               ? "ok" : "failed");
#else
        printf("BLOCK %s\n", mmap(at, 1 << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == at
               ? "ok" : "failed");
#endif
    }
    if (!open_game(argv[2]))
        return 1;
    for (i = 5; i < argc; i++)
    {
        const char *op = argv[i], *arg = strchr(op, '=');
        long n;
        arg = arg ? arg + 1 : "";
        n = atol(arg);
        if (!strncmp(op, "code=", 5))
            while (n--)
            {
                crossings = samples = 0;
                step(0);
                printf("C %ld %d %d %ld %ld\n", counter, block_code(0, 0, 480),
                       block_code(240, 130, 240), crossings, samples);
            }
        else if (!strncmp(op, "run=", 4))
            while (n--)
                step(0);
        else if (!strncmp(op, "hash=", 5))
            while (n--)
                step(1);
        else if (!strcmp(op, "size"))
            printf("SIZE %zu\n", p_retro_serialize_size());
        else if (!strncmp(op, "small=", 6))
        {
            void *buf = malloc(n > 0 ? n : 1);
            printf("SMALL %s\n", p_retro_serialize(buf, (size_t)n) ? "ok" : "refused");
            free(buf);
        }
        else if (!strncmp(op, "context=", 8))
            context_answer = (int)n;
        else if (!strncmp(op, "save=", 5))
        {
            size_t size = p_retro_serialize_size();
            void *buf = size ? malloc(size) : NULL;
            char side[1200];
            double t = now_ms();
            int ok = buf && p_retro_serialize(buf, size);
            t = now_ms() - t;
            printf("SAVE %s size=%zu ms=%.1f counter=%ld\n", ok ? "ok" : "refused", size, t, counter);
            if (ok)
            {
                FILE *f = fopen(arg, "wb");
                if (!f || fwrite(buf, 1, size, f) != size)
                    printf("ERR cannot write %s\n", arg);
                if (f)
                    fclose(f);
                snprintf(side, sizeof(side), "%s.pos", arg);
                f = fopen(side, "w");
                if (f)
                {
                    fprintf(f, "%ld\n", counter);
                    fclose(f);
                }
            }
            free(buf);
        }
        else if (!strncmp(op, "load=", 5))
        {
            FILE *f = fopen(arg, "rb");
            long size = 0, at = -1;
            void *buf = NULL;
            char side[1200];
            double t;
            int ok;
            if (f)
            {
                fseek(f, 0, SEEK_END);
                size = ftell(f);
                fseek(f, 0, SEEK_SET);
                buf = malloc(size ? size : 1);
                if (fread(buf, 1, size, f) != (size_t)size)
                    size = 0;
                fclose(f);
            }
            snprintf(side, sizeof(side), "%s.pos", arg);
            f = fopen(side, "r");
            if (f)
            {
                if (fscanf(f, "%ld", &at) != 1)
                    at = -1;
                fclose(f);
            }
            t = now_ms();
            ok = buf && p_retro_unserialize(buf, size);
            t = now_ms() - t;
            if (ok && at >= 0)
                counter = at;
            printf("LOAD %s ms=%.1f counter=%ld\n", ok ? "ok" : "refused", t, counter);
            free(buf);
        }
        else if (!strncmp(op, "rounds=", 7))
        {
            size_t size = p_retro_serialize_size();
            void *buf = malloc(size ? size : 1);
            long r, bad = 0, first_rss = 0, at;
            for (r = 0; r < n; r++)
            {
                int k;
                for (k = 0; k < 12; k++) /* more than 10 apart: not "rewind" */
                    step(0);
                at = counter;
                bad += !p_retro_serialize(buf, size);
                step(0); step(0); step(0);
                if (p_retro_unserialize(buf, size))
                    counter = at;
                else
                    bad++;
                if (r == 4)
                    first_rss = rss_kb();
            }
            printf("ROUNDS %ld failed=%ld rss_kb_after_5=%ld rss_kb_end=%ld\n", n, bad, first_rss,
                   rss_kb());
            free(buf);
        }
        else if (!strncmp(op, "saveevery=", 10))
        {
            size_t size = p_retro_serialize_size();
            void *buf = malloc(size ? size : 1);
            long ok = 0, k;
            for (k = 0; k < n; k++)
            {
                step(0);
                ok += p_retro_serialize(buf, size) ? 1 : 0;
            }
            free(buf);
            printf("SAVEEVERY %ld accepted=%ld\n", n, ok);
        }
        else if (!strncmp(op, "maps=", 5))
        {
            FILE *in = fopen("/proc/self/maps", "r"), *out = fopen(arg, "w");
            int c;
            while (in && out && (c = fgetc(in)) != EOF)
                fputc(c, out);
            if (in)
                fclose(in);
            if (out)
                fclose(out);
        }
        else if (!strncmp(op, "ppm=", 4))
        {
            FILE *f = fopen(arg, "wb");
            unsigned k;
            if (f && picture)
            {
                fprintf(f, "P6 %u %u 255\n", picture_w, picture_h);
                for (k = 0; k < picture_w * picture_h; k++)
                {
                    fputc((picture[k] >> 16) & 255, f);
                    fputc((picture[k] >> 8) & 255, f);
                    fputc(picture[k] & 255, f);
                }
            }
            if (f)
                fclose(f);
        }
        else if (!strncmp(op, "rm=", 3))
            remove(arg);
        else if (!strncmp(op, "mv=", 3))
        {
            char from[1200];
            const char *comma = strchr(arg, ',');
            if (comma)
            {
                snprintf(from, sizeof(from), "%.*s", (int)(comma - arg), arg);
                if (rename(from, comma + 1) != 0)
                    printf("MV failed\n");
            }
        }
        else if (!strcmp(op, "unload"))
        {
            close_game();
            printf("UNLOADED\n");
        }
        else if (!strncmp(op, "open=", 5))
        {
            close_game();
            if (!open_game(arg))
                return 1;
            printf("OPENED\n");
        }
        else
        {
            fprintf(stderr, "unknown op %s\n", op);
            return 2;
        }
        if (shutdown_asked)
            printf("ERR the core asked to shut down\n");
    }
    close_game();
    printf("END\n");
    return 0;
}
