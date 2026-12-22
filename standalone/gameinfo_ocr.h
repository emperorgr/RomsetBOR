/*
 * RomsetBOR - image decoding (PNG/JPEG/GIF all frames), preprocessing and
 * Tesseract OCR for the game-info extractor.
 */
#ifndef FB_GAMEINFO_OCR_H
#define FB_GAMEINFO_OCR_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 1 when a usable Tesseract executable and tessdata were found. */
int gi_ocr_available(void);

/* Expose the located Tesseract executable / tessdata directory (for the
 * portable document helper). Returns 1 when found. */
int gi_ocr_get_tool(char *exe, size_t exe_cap, char *data_dir, size_t data_cap);

/* The -l language string built from the installed traineddata files
 * (eng plus ita/spa/por/fra/deu/ell/jpn when present). */
const char *gi_ocr_lang_string(void);

/* Optional preferred language codes (e.g. "eng,spa"); missing traineddata is
 * skipped and the list always falls back to eng. */
void gi_ocr_set_langs_csv(const char *csv);

/* Decode an image (GIF uses every frame) and OCR it.  Returns 1 when the
 * image decoded; *text_out is malloc'ed UTF-8 text (possibly empty),
 * *frames_out receives the frame count and *ok_frames_out the number of
 * frames with non-empty OCR text. */
int gi_ocr_image_bytes(const unsigned char *data, size_t len,
                       char **text_out, int *frames_out, int *ok_frames_out);

#ifdef __cplusplus
}
#endif

#endif
