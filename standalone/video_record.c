/*
 * FartsBOR - raw RGB + PCM recording through ffmpeg.
 *
 * On Windows two pipes are used: video frames on ffmpeg stdin and PCM on a
 * named pipe. On other platforms a raw-file fallback is used.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "video_record.h"

#ifdef _WIN32
#include <windows.h>

static HANDLE g_video_write = INVALID_HANDLE_VALUE;
static HANDLE g_video_read = INVALID_HANDLE_VALUE;
static HANDLE g_audio_pipe = INVALID_HANDLE_VALUE;
static HANDLE g_process = NULL;
static HANDLE g_thread = NULL;
static HANDLE g_connect_thread = NULL;
static volatile LONG g_audio_connected;
static char g_audio_name[256];
static char g_output[1024];
static int g_active;
static int g_failed;
static int g_paused;
static int g_width, g_height;
static unsigned long g_counter;
static char g_encoder[64];

static void probe_encoder(const char *ffmpeg_path)
{
    char cmd[1400];
    char buf[8192];
    size_t got = 0;
    buf[0] = 0;
    FILE *p;
    g_encoder[0] = 0;
    snprintf(cmd, sizeof(cmd), "\"%s\" -hide_banner -encoders 2>&1", ffmpeg_path);
    p = _popen(cmd, "r");
    if (!p)
        return;
    while (got + 1 < sizeof(buf) && fgets(buf + got, (int)(sizeof(buf) - got), p))
        got = strlen(buf);
    _pclose(p);
    if (strstr(buf, "libx264"))
        snprintf(g_encoder, sizeof(g_encoder), "libx264");
    else if (strstr(buf, "libopenh264"))
        snprintf(g_encoder, sizeof(g_encoder), "libopenh264");
    else
        snprintf(g_encoder, sizeof(g_encoder), "h264_mf");
}

static DWORD WINAPI audio_connect_thread(LPVOID param)
{
    BOOL ok;
    DWORD e;
    (void)param;
    ok = ConnectNamedPipe(g_audio_pipe, NULL);
    e = ok ? 0 : GetLastError();
    if (ok || e == ERROR_PIPE_CONNECTED)
        InterlockedExchange(&g_audio_connected, 1);
    return 0;
}

static void close_handles(void)
{
    if (g_video_write != INVALID_HANDLE_VALUE)
    {
        CloseHandle(g_video_write);
        g_video_write = INVALID_HANDLE_VALUE;
    }
    if (g_audio_pipe != INVALID_HANDLE_VALUE)
    {
        DisconnectNamedPipe(g_audio_pipe);
        CloseHandle(g_audio_pipe);
        g_audio_pipe = INVALID_HANDLE_VALUE;
    }
    if (g_video_read != INVALID_HANDLE_VALUE)
    {
        CloseHandle(g_video_read);
        g_video_read = INVALID_HANDLE_VALUE;
    }
    if (g_process)
    {
        CloseHandle(g_process);
        g_process = NULL;
    }
    if (g_thread)
    {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
}

int video_record_start(const char *ffmpeg_path, const char *output,
                       int width, int height, int fps, int sample_rate,
                       int channels)
{
    SECURITY_ATTRIBUTES sa;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd[4096];
    char nul[8] = "NUL";
    HANDLE nul_handle;
    int ok;

    video_record_stop();
    if (!ffmpeg_path || !ffmpeg_path[0] || !output || !output[0] ||
        width <= 0 || height <= 0 || fps <= 0)
        return 0;
    snprintf(g_output, sizeof(g_output), "%s", output);
    g_width = width;
    g_height = height;
    g_counter++;

    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    if (!CreatePipe(&g_video_read, &g_video_write, &sa, 0))
        return 0;
    SetHandleInformation(g_video_write, HANDLE_FLAG_INHERIT, 0);

    if (channels > 0)
    {
        snprintf(g_audio_name, sizeof(g_audio_name),
                 "\\\\.\\pipe\\romsetbor_audio_%lu_%lu",
                 (unsigned long)GetCurrentProcessId(), g_counter);
        g_audio_pipe = CreateNamedPipeA(
            g_audio_name,
            PIPE_ACCESS_OUTBOUND,
            PIPE_TYPE_BYTE | PIPE_WAIT,
            1, 1 << 20, 1 << 20, 0, NULL);
        if (g_audio_pipe == INVALID_HANDLE_VALUE)
        {
            close_handles();
            return 0;
        }
    }

    if (!g_encoder[0])
        probe_encoder(ffmpeg_path);
    if (!g_encoder[0])
    {
        fprintf(stderr, "record: no H.264 encoder in ffmpeg\n");
        close_handles();
        return 0;
    }
    {
        char audio_in[512] = "";
        char audio_codec[128] = "-an ";
        char video_opts[128];
        if (!strcmp(g_encoder, "libx264"))
            snprintf(video_opts, sizeof(video_opts), "-preset veryfast -crf 20");
        else if (!strcmp(g_encoder, "libopenh264"))
            snprintf(video_opts, sizeof(video_opts), "-b:v 4M -g 60");
        else
            snprintf(video_opts, sizeof(video_opts), "-b:v 4M");
        if (channels > 0)
        {
            snprintf(audio_in, sizeof(audio_in),
                     "-f s16le -ar %d -ac %d -i \"%s\" ",
                     sample_rate, channels, g_audio_name);
            snprintf(audio_codec, sizeof(audio_codec), "-c:a aac -b:a 192k -shortest ");
        }
        snprintf(cmd, sizeof(cmd),
                 "\"%s\" -hide_banner -loglevel error -y "
                 "-f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i pipe:0 "
                 "%s"
                 "-c:v %s %s -pix_fmt yuv420p "
                 "%s\"%s\"",
                 ffmpeg_path, width, height, fps,
                 audio_in, g_encoder, video_opts, audio_codec, output);
    }
    fprintf(stderr, "record: encoder %s%s\n", g_encoder,
            channels > 0 ? " + aac" : " (no audio)");

    nul_handle = CreateFileA(nul, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = g_video_read;
    si.hStdOutput = nul_handle != INVALID_HANDLE_VALUE ? nul_handle : GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = nul_handle != INVALID_HANDLE_VALUE ? nul_handle : GetStdHandle(STD_ERROR_HANDLE);
    memset(&pi, 0, sizeof(pi));
    ok = CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL,
                        &si, &pi);
    if (nul_handle != INVALID_HANDLE_VALUE)
        CloseHandle(nul_handle);
    CloseHandle(g_video_read);
    g_video_read = INVALID_HANDLE_VALUE;
    if (!ok)
    {
        fprintf(stderr, "record: cannot start ffmpeg: %s\n", cmd);
        close_handles();
        return 0;
    }
    g_process = pi.hProcess;
    CloseHandle(pi.hThread);
    g_thread = NULL;
    g_audio_connected = 0;
    if (channels > 0)
    {
        /* ffmpeg opens both inputs during startup. Connect the audio pipe from a
           worker thread and do not wait for it: audio is dropped until it connects. */
        g_connect_thread = CreateThread(NULL, 0, audio_connect_thread, NULL, 0, NULL);
        if (!g_connect_thread)
        {
            fprintf(stderr, "record: cannot start audio connect thread (error %lu)\n",
                    (unsigned long)GetLastError());
            TerminateProcess(g_process, 1);
            close_handles();
            return 0;
        }
    }
    else
        InterlockedExchange(&g_audio_connected, 1);
    g_active = 1;
    g_failed = 0;
    g_paused = 0;
    fprintf(stderr, "record: started %dx%d @ %d fps -> %s%s\n", width, height, fps,
            output, (InterlockedCompareExchange(&g_audio_connected, 1, 1) ? "" : " (audio connecting)"));
    return 1;
}

int video_record_active(void) { return g_active; }
int video_record_failed(void) { return g_failed; }
const char *video_record_output(void) { return g_output; }
int video_record_paused(void) { return g_paused; }

void video_record_set_paused(int paused) { g_paused = paused ? 1 : 0; }

void video_record_frame(const uint8_t *rgb, int width, int height)
{
    DWORD written = 0;
    DWORD total, offset = 0;
    if (!g_active || g_paused || g_failed || !rgb)
        return;
    if (width != g_width || height != g_height)
    {
        fprintf(stderr, "record: frame size changed (%dx%d -> %dx%d), stopping\n",
                g_width, g_height, width, height);
        g_failed = 1;
        return;
    }
    total = (DWORD)(width * height * 3);
    while (offset < total)
    {
        if (!WriteFile(g_video_write, rgb + offset, total - offset, &written, NULL) || !written)
        {
            g_failed = 1;
            return;
        }
        offset += written;
    }
}

void video_record_audio(const int16_t *pcm, int frames)
{
    DWORD written = 0;
    DWORD total, offset = 0;
    if (!g_active || g_paused || g_failed || !pcm || frames <= 0)
        return;
    if (g_audio_pipe == INVALID_HANDLE_VALUE)
        return;
    if (InterlockedCompareExchange(&g_audio_connected, 1, 1) == 0)
        return;
    total = (DWORD)(frames * 4);
    while (offset < total)
    {
        if (!WriteFile(g_audio_pipe, (const char *)pcm + offset, total - offset,
                       &written, NULL) || !written)
        {
            g_failed = 1;
            return;
        }
        offset += written;
    }
}

void video_record_stop(void)
{
    if (g_active || g_process)
    {
        DWORD code = 0;
        if (g_video_write != INVALID_HANDLE_VALUE)
        {
            CloseHandle(g_video_write);
            g_video_write = INVALID_HANDLE_VALUE;
        }
        if (g_audio_pipe != INVALID_HANDLE_VALUE)
        {
            DisconnectNamedPipe(g_audio_pipe);
            CloseHandle(g_audio_pipe);
            g_audio_pipe = INVALID_HANDLE_VALUE;
        }
        if (g_process)
        {
            if (WaitForSingleObject(g_process, 20000) == WAIT_TIMEOUT)
            {
                fprintf(stderr, "record: ffmpeg did not finish within 20 s, terminating it\n");
                TerminateProcess(g_process, 1);
                WaitForSingleObject(g_process, 5000);
            }
            GetExitCodeProcess(g_process, &code);
            if (code != 0)
                fprintf(stderr, "record: ffmpeg exit code %lu\n", (unsigned long)code);
            else
                fprintf(stderr, "record: finished %s\n", g_output);
        }
        if (g_connect_thread)
        {
            WaitForSingleObject(g_connect_thread, 2000);
            CloseHandle(g_connect_thread);
            g_connect_thread = NULL;
        }
        InterlockedExchange(&g_audio_connected, 0);
    }
    g_active = 0;
    g_paused = 0;
    close_handles();
}

#else /* !_WIN32 */

/* Minimal fallback: record raw frames to a file; no muxing. */
static FILE *g_file;
static int g_active;
static char g_output[1024];
int video_record_start(const char *ffmpeg_path, const char *output, int width,
                       int height, int fps, int rate, int channels)
{
    (void)ffmpeg_path; (void)width; (void)height; (void)fps; (void)rate; (void)channels;
    video_record_stop();
    g_file = fopen(output, "wb");
    if (!g_file) return 0;
    snprintf(g_output, sizeof(g_output), "%s", output);
    g_active = 1;
    return 1;
}
int video_record_active(void) { return g_active; }
int video_record_failed(void) { return 0; }
const char *video_record_output(void) { return g_output; }
void video_record_frame(const uint8_t *rgb, int w, int h)
{
    if (g_file && rgb && w > 0 && h > 0) fwrite(rgb, 1, (size_t)w * h * 3, g_file);
}
void video_record_audio(const int16_t *pcm, int frames)
{
    (void)pcm; (void)frames;
}
void video_record_set_paused(int paused) { (void)paused; }
int video_record_paused(void) { return 0; }
void video_record_stop(void)
{
    if (g_file) fclose(g_file);
    g_file = NULL;
    g_active = 0;
}
#endif
