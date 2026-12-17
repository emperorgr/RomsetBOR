/*
 * RomsetBOR - real gameplay test.
 *
 * Runs the auto-play inputs from the host and decides whether a level really
 * ran: gameplay state with entities, at least 30 seconds of play, frames
 * advancing, no black/frozen screen, no return to the menu and no crash.
 * The result is written as one JSON object for Romset Studio.
 */

#ifndef FB_GAMEPLAY_TEST_H
#define FB_GAMEPLAY_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

int gameplay_test_begin(const char *path, int seconds, int exit_after);
int gameplay_test_active(void);
int gameplay_test_should_quit(void);
void gameplay_test_frame(int state, int entities, const unsigned int *fb, int width, int height);
void gameplay_test_engine_ready(void);
void gameplay_test_log(const char *line);
void gameplay_test_engine_exit(int status);
void gameplay_test_end(const char *reason);
int gameplay_test_finished(void);

#ifdef __cplusplus
}
#endif

#endif
