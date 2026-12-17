/*
 * FartsBOR - raw RGB + PCM recording through ffmpeg (Windows two-pipe).
 */

#ifndef FB_VIDEO_RECORD_H
#define FB_VIDEO_RECORD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Starts ffmpeg. ffmpeg_path is the executable; output is the MP4 path.
 * video is RGB24 frames of width*height*3; audio is interleaved s16 stereo. */
int video_record_start(const char *ffmpeg_path, const char *output,
                       int width, int height, int fps, int sample_rate,
                       int channels);
int video_record_active(void);
int video_record_failed(void);
const char *video_record_output(void);
void video_record_frame(const uint8_t *rgb, int width, int height);
void video_record_audio(const int16_t *pcm, int frames);
void video_record_set_paused(int paused);
int video_record_paused(void);
void video_record_stop(void);

#ifdef __cplusplus
}
#endif

#endif
