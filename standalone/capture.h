/*
 * FartsBOR - screenshot candidates and capture.json writer.
 */

#ifndef FB_CAPTURE_H
#define FB_CAPTURE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAP_STATE_NONE      0
#define CAP_STATE_TITLE     1
#define CAP_STATE_SELECT    2
#define CAP_STATE_GAMEPLAY  3
#define CAP_STATE_GAMEOVER  4
#define CAP_STATE_STAGE     5

int capture_init(const char *dir, int post_shader);
void capture_set_engine(const char *engine_id);
const char *capture_dir(void);
int capture_dir_ok(void);

/* Offer a frame for one state. Only better-scoring candidates replace the
 * current best. */
int capture_consider(int state, const uint32_t *argb, int width, int height,
                     int frame_no, int entity_count);

/* Same, with the gameplay detection details recorded in capture.json. */
int capture_consider_meta(int state, const uint32_t *argb, int width, int height,
                          int frame_no, int entity_count, int enemies_onscreen,
                          const char *level_name);

/* Requested slots and failure reasons written to capture.json. */
void capture_set_request_mask(unsigned mask);
void capture_record_failure(int state, const char *reason);

/* Optional gameplay metadata (time_to_first_fight_ms, training/tutorial flags)
 * written as extra optional fields on the accepted gameplay entry. */
void capture_set_gameplay_stats(int first_fight_ms, int tutorial_seen, int training_only);

/* 1 when a usable candidate exists for the state. */
int capture_has(int state);

/* Reset the stability window of one state (candidate files are kept). */
void capture_reset_stability(int state);

/* Diagnostic frame written as gameplay_rejected.png when a requested gameplay
 * capture is rejected (not listed as an accepted capture.json image). */
int capture_save_rejected(const uint32_t *argb, int width, int height);

/* Write <state>.png files and capture.json. Returns number written. */
int capture_save_all(void);

/* Manual F12 screenshot. Returns 1 on success. */
int capture_save_manual(const uint32_t *argb, int width, int height,
                        const char *engine);

int capture_post_shader(void);
void capture_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
