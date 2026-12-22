/*
 * RomsetBOR - marks where one engine's writable data begins and ends.
 *
 * Compiled twice and linked first and last into each engine listed in
 * FB_STATE_EXTRA_ENGINES, so that the engine's .data and .bss can be found
 * without giving every engine sections of its own (a Windows program is
 * limited to 96).
 */
#ifdef FB_STATE_MARK_END
char fb_state_data_end[16] = {1};
char fb_state_bss_end[16];
#else
char fb_state_data_begin[16] = {1};
char fb_state_bss_begin[16];
#endif
