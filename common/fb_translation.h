/*
 * FartsBOR - in-engine translation table and --dump-text collector.
 *
 * The translation file is UTF-8 text:
 *
 *   original=translation
 *   escaped\=key=value with \n newline
 *   [scene]
 *   ...
 *   [script]
 *   ...
 *
 * Lines before the first section belong to the global table. Entries in
 * [scene] / [script] are accepted as additional tables; the engine hooks use
 * the global table (sections override global entries with the same key when
 * the whole file is merged for display).
 */

#ifndef FB_TRANSLATION_H
#define FB_TRANSLATION_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Load/replace the translation table. Returns 1 on success, 0 on error. */
int fb_translation_load(const char *path);
void fb_translation_clear(void);
int fb_translation_loaded(void);
const char *fb_translation_error(void);

/* Returns `text` when no translation matched, otherwise `buffer` with the
 * translated (and ASCII-transliterated) text. `buffer` is NUL terminated. */
const char *fb_translation_apply(const char *text, char *buffer, size_t size);

/* --dump-text: open a fresh file, record distinct displayed strings and
 * flush them with translation-file style escaping. */
int fb_text_dump_open(const char *path);
void fb_text_dump_record(const char *text);
void fb_text_dump_flush(void);
void fb_text_dump_close(void);
int fb_text_dump_active(void);
const char *fb_text_dump_path(void);

#ifdef __cplusplus
}
#endif

#endif
