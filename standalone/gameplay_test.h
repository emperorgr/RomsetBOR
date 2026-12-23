/*
 * RomsetBOR - real gameplay test.
 *
 * Runs the auto-play inputs from the host and decides whether a real playable
 * level and a sustained real fight were reached: strict frame predicate from
 * fb_engine_get_capture_info (playable level, controllable player that reacted
 * to input, visible HUD, visible live enemy on screen), sustained for one
 * second.  Reports loads / reaches level / real fight separately, records
 * time_to_first_fight_ms, and flags tutorial/training-only play separately.
 * The result is written as one JSON object for Romset Studio.
 */

#ifndef FB_GAMEPLAY_TEST_H
#define FB_GAMEPLAY_TEST_H

#include "fb_state.h"

#ifdef __cplusplus
extern "C" {
#endif

int gameplay_test_begin(const char *path, int seconds, int exit_after);
void gameplay_test_set_stop_after_fight_ms(int ms);
int gameplay_test_active(void);
int gameplay_test_should_quit(void);
void gameplay_test_frame(int state, int entities, const unsigned int *fb, int width, int height,
                         const fb_capture_info *info);
void gameplay_test_engine_ready(void);
void gameplay_test_set_extra_seconds(int seconds);
void gameplay_test_set_exploring(void);
void gameplay_test_log(const char *line);
void gameplay_test_engine_exit(int status);
void gameplay_test_end(const char *reason);
int gameplay_test_finished(void);

#ifdef __cplusplus
}
#endif

#endif
