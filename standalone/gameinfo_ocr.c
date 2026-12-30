/*
 * RomsetBOR - image decoding, GIF frame compositing, preprocessing and
 * hidden Tesseract invocation for --extract-info.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <process.h>
#else
#include <unistd.h>
#endif

#include "stb_image.h"
#include "stb_image_write.h"
#include "gameinfo_ocr.h"

#ifdef _WIN32
#define ocr_getpid _getpid
#else
#define ocr_getpid getpid
#endif

static int ocr_file_exists(const char *path)
{
    struct stat st;
    return path && path[0] && stat(path, &st) == 0 && (st.st_mode & S_IFMT) != S_IFDIR;
}

static int ocr_dir_exists(const char *path)
{
    struct stat st;
    return path && path[0] && stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int ocr_find_tess(char *exe, size_t exe_cap, char *data_dir, size_t data_cap)
{
    const char *e = getenv("TESSERACT_CMD");
    const char *d;
    const char *exes[10];
    const char *dirs[10];
    char exe_buf[6][1024];
    char dir_buf[6][1024];
    char self[1024];
    char *slash;
    int i, n = 0;

    exe[0] = 0;
    data_dir[0] = 0;
    if (e && e[0] && ocr_file_exists(e))
    {
        snprintf(exe, exe_cap, "%s", e);
        d = getenv("TESSDATA_PREFIX");
        if (d && d[0])
        {
            snprintf(dir_buf[0], sizeof(dir_buf[0]), "%s", d);
            if (ocr_dir_exists(dir_buf[0]))
                snprintf(data_dir, data_cap, "%s", dir_buf[0]);
        }
        if (!data_dir[0])
        {
            snprintf(dir_buf[1], sizeof(dir_buf[1]), "%s", e);
            slash = strrchr(dir_buf[1], '/');
            if (!slash) slash = strrchr(dir_buf[1], '\\');
            if (slash)
            {
                *slash = 0;
                snprintf(dir_buf[2], sizeof(dir_buf[2]), "%s/tessdata", dir_buf[1]);
                if (ocr_dir_exists(dir_buf[2]))
                    snprintf(data_dir, data_cap, "%s", dir_buf[2]);
            }
        }
        return 1;
    }

    d = getenv("ROMSETBOR_TESSERACT");
    if (d && d[0] && ocr_file_exists(d))
    {
        snprintf(exe, exe_cap, "%s", d);
        snprintf(dir_buf[0], sizeof(dir_buf[0]), "%s", d);
        slash = strrchr(dir_buf[0], '/');
        if (!slash) slash = strrchr(dir_buf[0], '\\');
        if (slash)
        {
            *slash = 0;
            snprintf(dir_buf[1], sizeof(dir_buf[1]), "%s/tessdata", dir_buf[0]);
            if (ocr_dir_exists(dir_buf[1]))
                snprintf(data_dir, data_cap, "%s", dir_buf[1]);
        }
        return 1;
    }

    self[0] = 0;
#ifdef _WIN32
    {
        DWORD len = GetModuleFileNameA(NULL, self, (DWORD)sizeof(self));
        if (len == 0 || len >= sizeof(self))
            self[0] = 0;
        else
        {
            slash = strrchr(self, '\\');
            if (!slash) slash = strrchr(self, '/');
            if (slash) *slash = 0;
        }
    }
#else
    snprintf(self, sizeof(self), ".");
#endif
    if (self[0])
    {
        snprintf(exe_buf[n], sizeof(exe_buf[n]), "%s/tools/tesseract/tesseract.exe", self);
        snprintf(dir_buf[n], sizeof(dir_buf[n]), "%s/tools/tesseract/tessdata", self);
        exes[n] = exe_buf[n]; dirs[n] = dir_buf[n]; n++;
    }
    snprintf(exe_buf[n], sizeof(exe_buf[n]),
             "C:/Program Files/Tesseract-OCR/tesseract.exe");
    snprintf(dir_buf[n], sizeof(dir_buf[n]),
             "C:/Program Files/Tesseract-OCR/tessdata");
    exes[n] = exe_buf[n]; dirs[n] = dir_buf[n]; n++;
    exes[n] = NULL; dirs[n] = NULL;

    for (i = 0; exes[i]; i++)
    {
        if (!ocr_file_exists(exes[i]))
            continue;
        snprintf(exe, exe_cap, "%s", exes[i]);
        if (ocr_dir_exists(dirs[i]))
            snprintf(data_dir, data_cap, "%s", dirs[i]);
        else
        {
            char tmp[1024], tmp2[1200];
            snprintf(tmp, sizeof(tmp), "%s", exes[i]);
            slash = strrchr(tmp, '/');
            if (!slash) slash = strrchr(tmp, '\\');
            if (slash)
            {
                *slash = 0;
                snprintf(tmp2, sizeof(tmp2), "%s/tessdata", tmp);
                if (ocr_dir_exists(tmp2))
                    snprintf(data_dir, data_cap, "%s", tmp2);
            }
        }
        return 1;
    }
#ifdef _WIN32
    {
        char found[MAX_PATH];
        DWORD r = SearchPathA(NULL, "tesseract.exe", NULL, MAX_PATH, found, NULL);
        if (r > 0 && r < MAX_PATH)
        {
            snprintf(exe, exe_cap, "%s", found);
            snprintf(dir_buf[0], sizeof(dir_buf[0]), "%s", found);
            slash = strrchr(dir_buf[0], '\\');
            if (!slash) slash = strrchr(dir_buf[0], '/');
            if (slash)
            {
                *slash = 0;
                snprintf(dir_buf[1], sizeof(dir_buf[1]), "%s/tessdata", dir_buf[0]);
                if (ocr_dir_exists(dir_buf[1]))
                    snprintf(data_dir, data_cap, "%s", dir_buf[1]);
            }
            return 1;
        }
    }
#endif
    return 0;
}

int gi_ocr_available(void)
{
    char exe[1024], data[1024];
    return ocr_find_tess(exe, sizeof(exe), data, sizeof(data));
}

int gi_ocr_get_tool(char *exe, size_t exe_cap, char *data_dir, size_t data_cap)
{
    return ocr_find_tess(exe, exe_cap, data_dir, data_cap);
}

static char ocr_preferred_csv[128];
static char ocr_override_langs[128];

void gi_ocr_set_langs_csv(const char *csv)
{
    char exe[1024], data[1024];
    char wanted[8][8];
    int n = 0, i;
    size_t used = 0;

    ocr_override_langs[0] = 0;
    snprintf(ocr_preferred_csv, sizeof(ocr_preferred_csv), "%s", csv ? csv : "");
    if (!ocr_find_tess(exe, sizeof(exe), data, sizeof(data)) || !data[0])
        return;
    {
        char buf[128], *tok, *save = NULL;
        snprintf(buf, sizeof(buf), "%s", ocr_preferred_csv);
        for (tok = strtok_r(buf, ",+ ", &save); tok && n < 8; tok = strtok_r(NULL, ",+ ", &save))
        {
            char path[1200];
            if (strlen(tok) >= sizeof(wanted[0])) continue;
            snprintf(path, sizeof(path), "%s/%s.traineddata", data, tok);
            if (!ocr_file_exists(path)) continue;
            snprintf(wanted[n], sizeof(wanted[0]), "%s", tok);
            n++;
        }
    }
    if (n == 0)
    {
        snprintf(ocr_override_langs, sizeof(ocr_override_langs), "eng");
        return;
    }
    for (i = 0; i < n; i++)
    {
        if (used + strlen(wanted[i]) + 2 >= sizeof(ocr_override_langs))
            break;
        if (used) ocr_override_langs[used++] = '+';
        used += (size_t)snprintf(ocr_override_langs + used,
                                 sizeof(ocr_override_langs) - used, "%s", wanted[i]);
    }
}

const char *gi_ocr_lang_string(void)
{
    static char langs[128];
    static int built = 0;
    static const char *wanted[] = { "eng", "ita", "spa", "por", "fra", "deu", "ell", "jpn" };
    char exe[1024], data[1024];
    size_t used = 0, i;

    if (built)
        return langs;
    built = 1;
    langs[0] = 0;
    if (!ocr_find_tess(exe, sizeof(exe), data, sizeof(data)) || !data[0])
    {
        snprintf(langs, sizeof(langs), "eng");
        return langs;
    }
    for (i = 0; i < sizeof(wanted) / sizeof(wanted[0]); i++)
    {
        char path[1200];
        snprintf(path, sizeof(path), "%s/%s.traineddata", data, wanted[i]);
        if (!ocr_file_exists(path))
            continue;
        if (used + strlen(wanted[i]) + 2 >= sizeof(langs))
            break;
        if (used)
            langs[used++] = '+';
        used += (size_t)snprintf(langs + used, sizeof(langs) - used, "%s", wanted[i]);
    }
    if (!langs[0])
        snprintf(langs, sizeof(langs), "eng");
    return langs;
}

/* ------------------------------------------------------------------------ */
/* GIF decoder (all frames)                                                 */
/* ------------------------------------------------------------------------ */

typedef void (*gif_frame_cb)(const unsigned char *rgba, int w, int h,
                             int index, void *user);

static int gif_skip_blocks_buf(const unsigned char *d, size_t len, size_t *pos)
{
    while (*pos < len)
    {
        unsigned int n = d[(*pos)++];
        if (n == 0) return 1;
        if (*pos + n > len) return 0;
        *pos += n;
    }
    return 0;
}

static int gif_count_frames(const unsigned char *d, size_t len)
{
    size_t pos = 13;
    unsigned int packed;
    int count = 0;
    if (!d || len < 13 || (memcmp(d, "GIF87a", 6) && memcmp(d, "GIF89a", 6)))
        return 0;
    packed = d[10];
    if (packed & 0x80)
    {
        size_t n = (size_t)3 * (1u << ((packed & 7) + 1));
        if (pos + n > len) return 0;
        pos += n;
    }
    while (pos < len)
    {
        unsigned int b = d[pos++];
        if (b == 0x3B) break;
        if (b == 0x21)
        {
            if (pos >= len) break;
            pos++; /* label */
            if (!gif_skip_blocks_buf(d, len, &pos)) break;
        }
        else if (b == 0x2C)
        {
            unsigned int ip;
            if (pos + 9 > len) break;
            ip = d[pos + 8];
            pos += 9;
            if (ip & 0x80)
            {
                size_t n = (size_t)3 * (1u << ((ip & 7) + 1));
                if (pos + n > len) break;
                pos += n;
            }
            if (pos >= len) break;
            pos++; /* LZW min code size */
            if (!gif_skip_blocks_buf(d, len, &pos)) break;
            count++;
        }
        else
            break;
    }
    return count;
}

typedef struct
{
    const unsigned char *d;
    size_t len;
    size_t pos;
} gif_rd;

static int gif_u8(gif_rd *r, unsigned int *v)
{
    if (r->pos >= r->len) return 0;
    *v = r->d[r->pos++];
    return 1;
}

static int gif_u16(gif_rd *r, unsigned int *v)
{
    unsigned int a, b;
    if (!gif_u8(r, &a) || !gif_u8(r, &b)) return 0;
    *v = a | (b << 8);
    return 1;
}

static int gif_read_subblocks(gif_rd *r, unsigned char **out, size_t *outlen)
{
    size_t cap = 4096, len = 0;
    unsigned char *buf = (unsigned char *)malloc(cap);
    if (!buf) return 0;
    for (;;)
    {
        unsigned int n;
        if (!gif_u8(r, &n)) { free(buf); return 0; }
        if (n == 0) break;
        if (r->pos + n > r->len) { free(buf); return 0; }
        if (len + n > cap)
        {
            while (len + n > cap) cap *= 2;
            {
                unsigned char *nb = (unsigned char *)realloc(buf, cap);
                if (!nb) { free(buf); return 0; }
                buf = nb;
            }
        }
        memcpy(buf + len, r->d + r->pos, n);
        r->pos += n;
        len += n;
    }
    *out = buf;
    *outlen = len;
    return 1;
}

static int gif_skip_subblocks(gif_rd *r)
{
    unsigned char *tmp = NULL;
    size_t n = 0;
    int ok = gif_read_subblocks(r, &tmp, &n);
    free(tmp);
    return ok;
}

static void gif_lzw_decode(const unsigned char *src, size_t srclen, int min_code_size,
                           unsigned char *out, size_t outcap, size_t *outlen)
{
    int clear, eoi, next, bits, prev = -1;
    int prefix[4096];
    unsigned char suffix[4096];
    size_t bitpos = 0, outpos = 0;
    unsigned char first = 0;

    *outlen = 0;
    if (min_code_size < 2 || min_code_size > 11)
        return;
    clear = 1 << min_code_size;
    eoi = clear + 1;
    next = clear + 2;
    bits = min_code_size + 1;
    memset(prefix, 0, sizeof(prefix));
    memset(suffix, 0, sizeof(suffix));

    while (bitpos + (size_t)bits <= srclen * 8)
    {
        int code = 0, i;
        size_t bp = bitpos;
        unsigned char stack[4096];
        int sp = 0;
        for (i = 0; i < bits; i++)
        {
            size_t byte_i = bp >> 3;
            int bit_i = (int)(bp & 7);
            if (byte_i >= srclen) break;
            code |= ((src[byte_i] >> bit_i) & 1) << i;
            bp++;
        }
        bitpos += (size_t)bits;
        if (code == clear)
        {
            next = clear + 2;
            bits = min_code_size + 1;
            prev = -1;
            continue;
        }
        if (code == eoi)
            break;
        {
            int in_code = code;
            int cur = code;
            if (cur >= next)
            {
                if (prev < 0) break;
                stack[sp++] = first;
                cur = prev;
            }
            while (cur >= clear)
            {
                if (sp >= (int)sizeof(stack) || cur >= 4096)
                    break;
                stack[sp++] = suffix[cur];
                cur = prefix[cur];
            }
            if (cur < 0 || cur >= clear)
                break;
            first = (unsigned char)cur;
            if (sp < (int)sizeof(stack))
                stack[sp++] = first;
            if (prev >= 0 && next < 4096)
            {
                prefix[next] = prev;
                suffix[next] = first;
                next++;
                if (next == (1 << bits) && bits < 12)
                    bits++;
            }
            prev = in_code;
            while (sp > 0 && outpos < outcap)
                out[outpos++] = stack[--sp];
        }
    }
    *outlen = outpos;
}

static void gif_clear_rect(unsigned char *canvas, int cw, int ch,
                           int x, int y, int w, int h,
                           const unsigned char *pal, int pal_count, int bg_index)
{
    int xx, yy;
    unsigned char r = 0, g = 0, b = 0, a = 0;
    if (bg_index >= 0 && bg_index < pal_count)
    {
        r = pal[bg_index * 3];
        g = pal[bg_index * 3 + 1];
        b = pal[bg_index * 3 + 2];
        a = 255;
    }
    for (yy = y; yy < y + h; yy++)
    {
        if (yy < 0 || yy >= ch) continue;
        for (xx = x; xx < x + w; xx++)
        {
            unsigned char *p;
            if (xx < 0 || xx >= cw) continue;
            p = canvas + ((size_t)yy * (size_t)cw + (size_t)xx) * 4;
            p[0] = r; p[1] = g; p[2] = b; p[3] = a;
        }
    }
}

static int gif_decode(const unsigned char *data, size_t len,
                      gif_frame_cb cb, void *user, int *frames_out,
                      int *width_out, int *height_out)
{
    gif_rd rd;
    unsigned int w, h, packed, bg_index;
    unsigned char gct[256 * 3];
    int has_gct = 0, gct_count = 0;
    unsigned char *canvas = NULL;
    unsigned char *restore = NULL;
    int frame_index = 0;
    int gce_disposal = 0;
    int gce_transparent = -1;
    int last_disposal = 0;
    int last_x = 0, last_y = 0, last_w = 0, last_h = 0;
    size_t work_px = 0;     /* pixels decoded so far, over all frames */

    if (!data || len < 13)
        return 0;
    if (memcmp(data, "GIF87a", 6) && memcmp(data, "GIF89a", 6))
        return 0;
    rd.d = data; rd.len = len; rd.pos = 6;
    if (!gif_u16(&rd, &w) || !gif_u16(&rd, &h))
        return 0;
    if (w == 0 || h == 0 || w > 8192 || h > 8192)
        return 0;
    {
        unsigned int aspect;
        if (!gif_u8(&rd, &packed) || !gif_u8(&rd, &bg_index) || !gif_u8(&rd, &aspect))
            return 0;
    }
    if (packed & 0x80)
    {
        int n = 1 << ((packed & 7) + 1);
        size_t bytes = (size_t)n * 3;
        if (rd.pos + bytes > rd.len) return 0;
        memcpy(gct, rd.d + rd.pos, bytes);
        rd.pos += bytes;
        has_gct = 1;
        gct_count = n;
    }
    canvas = (unsigned char *)calloc((size_t)w * (size_t)h * 4, 1);
    if (!canvas) return 0;
    if (has_gct && bg_index < (unsigned int)gct_count)
    {
        int i;
        for (i = 0; i < (int)(w * h); i++)
        {
            canvas[i * 4 + 0] = gct[bg_index * 3 + 0];
            canvas[i * 4 + 1] = gct[bg_index * 3 + 1];
            canvas[i * 4 + 2] = gct[bg_index * 3 + 2];
            canvas[i * 4 + 3] = 255;
        }
    }

    while (rd.pos < rd.len)
    {
        unsigned int block;
        if (!gif_u8(&rd, &block))
            break;
        if (block == 0x3B)
            break;
        if (block == 0x21)
        {
            unsigned int label;
            if (!gif_u8(&rd, &label))
                break;
            if (label == 0xF9)
            {
                unsigned char *sb = NULL;
                size_t sl = 0;
                if (!gif_read_subblocks(&rd, &sb, &sl))
                    break;
                if (sl >= 4)
                {
                    gce_disposal = (sb[0] >> 2) & 7;
                    gce_transparent = (sb[0] & 1) ? sb[3] : -1;
                }
                free(sb);
            }
            else
            {
                if (!gif_skip_subblocks(&rd))
                    break;
            }
        }
        else if (block == 0x2C)
        {
            unsigned int ix, iy, iw, ih, ipacked;
            int lct_count = 0, lct_has = 0;
            unsigned char lct[256 * 3];
            const unsigned char *pal = gct;
            int pal_count = gct_count;
            int transparent = (gce_transparent >= 0 && gce_transparent <= 255) ?
                              gce_transparent : -1;
            int disposal = gce_disposal;
            unsigned int min_code;
            unsigned char *sub = NULL, *indices;
            size_t sublen = 0, idxlen = 0;
            int x, y;

            if (!gif_u16(&rd, &ix) || !gif_u16(&rd, &iy) ||
                !gif_u16(&rd, &iw) || !gif_u16(&rd, &ih) ||
                !gif_u8(&rd, &ipacked))
                break;
            if (ipacked & 0x80)
            {
                int n = 1 << ((ipacked & 7) + 1);
                size_t bytes = (size_t)n * 3;
                if (rd.pos + bytes > rd.len) break;
                memcpy(lct, rd.d + rd.pos, bytes);
                rd.pos += bytes;
                lct_has = 1;
                lct_count = n;
            }
            if (!gif_u8(&rd, &min_code)) break;
            if (!gif_read_subblocks(&rd, &sub, &sublen)) break;
            if (lct_has)
            {
                pal = lct;
                pal_count = lct_count;
            }
            if (last_disposal == 2)
                gif_clear_rect(canvas, (int)w, (int)h, last_x, last_y, last_w, last_h,
                               pal, pal_count, (int)bg_index);
            if (last_disposal == 3 && restore)
                memcpy(canvas, restore, (size_t)w * (size_t)h * 4);
            if (disposal == 3)
            {
                if (!restore)
                    restore = (unsigned char *)malloc((size_t)w * (size_t)h * 4);
                if (restore)
                    memcpy(restore, canvas, (size_t)w * (size_t)h * 4);
            }
            /* a frame descriptor can ask for 65535 x 65535 pixels, and the
             * copy loops below walk every one of them: cap each frame and
             * the total so a hostile file cannot stall the scan */
            if ((size_t)iw * (size_t)ih > ((size_t)1 << 26) ||
                (work_px += (size_t)iw * (size_t)ih) > ((size_t)1 << 29))
            {
                free(sub);
                break;
            }
            indices = (unsigned char *)calloc((size_t)iw * (size_t)ih, 1);
            if (!indices) { free(sub); break; }
            gif_lzw_decode(sub, sublen, (int)min_code, indices,
                           (size_t)iw * (size_t)ih, &idxlen);
            free(sub);
            {
                int pass, start, step;
                int dest_row = 0;
                int npass = (ipacked & 0x40) ? 4 : 1;
                for (pass = 0; pass < npass; pass++)
                {
                    if (npass == 1) { start = 0; step = 1; }
                    else if (pass == 0) { start = 0; step = 8; }
                    else if (pass == 1) { start = 4; step = 8; }
                    else if (pass == 2) { start = 2; step = 4; }
                    else { start = 1; step = 2; }
                    for (y = start; y < (int)ih; y += step, dest_row++)
                    {
                        if (dest_row >= (int)ih) break;
                        for (x = 0; x < (int)iw; x++)
                        {
                            size_t si = (size_t)dest_row * (size_t)iw + (size_t)x;
                            unsigned char idx = si < idxlen ? indices[si] : 0;
                            int cx = (int)ix + x;
                            int cy = (int)iy + y;
                            unsigned char *p;
                            if (idx == transparent)
                                continue;
                            if (idx >= pal_count)
                                continue;
                            if (cx < 0 || cx >= (int)w || cy < 0 || cy >= (int)h)
                                continue;
                            p = canvas + ((size_t)cy * (size_t)w + (size_t)cx) * 4;
                            p[0] = pal[idx * 3 + 0];
                            p[1] = pal[idx * 3 + 1];
                            p[2] = pal[idx * 3 + 2];
                            p[3] = 255;
                        }
                    }
                }
            }
            free(indices);
            if (cb)
                cb(canvas, (int)w, (int)h, frame_index, user);
            frame_index++;
            last_x = (int)ix; last_y = (int)iy;
            last_w = (int)iw; last_h = (int)ih;
            last_disposal = disposal;
            gce_disposal = 0;
            gce_transparent = -1;
            if (frame_index > 4096)
                break;
        }
        else
        {
            break;
        }
    }
    free(restore);
    free(canvas);
    if (frames_out) *frames_out = frame_index;
    if (width_out) *width_out = (int)w;
    if (height_out) *height_out = (int)h;
    return frame_index > 0;
}

/* ------------------------------------------------------------------------ */
/* Preprocess + Tesseract                                                   */
/* ------------------------------------------------------------------------ */

typedef struct
{
    char temp_dir[1024];
    char exe[1024];
    char tessdata[1024];
    char langs[128];
    int counter;
    char *text;
    size_t text_len, text_cap;
    int frames;
    int ok_frames;
    int failed;
    int gif_total;
    int gif_nsel;
    int gif_sel[32];
} ocr_state;

static void ocr_append_text(ocr_state *st, const char *text)
{
    size_t n = strlen(text);
    if (st->text_len + n + 2 >= st->text_cap)
    {
        size_t nc = st->text_cap ? st->text_cap * 2 : 4096;
        char *nt;
        while (nc < st->text_len + n + 2) nc *= 2;
        nt = (char *)realloc(st->text, nc);
        if (!nt) return;
        st->text = nt;
        st->text_cap = nc;
    }
    if (n)
    {
        if (st->text_len)
            st->text[st->text_len++] = '\n';
        memcpy(st->text + st->text_len, text, n);
        st->text_len += n;
        st->text[st->text_len] = 0;
    }
}

static unsigned char *ocr_preprocess(const unsigned char *rgba, int w, int h,
                                     int *out_w, int *out_h, int tall)
{
    int scale = 1;
    int ow, oh, x, y;
    unsigned char *gray, *bin;
    int hist[256];
    int total, thr, w_b, best_thr;
    long long sum_all, sum_b;
    double max_var = -1;
    long long mean;

    if (w <= 0 || h <= 0 || (long long)w * h > 0x7fffffffLL)
        return NULL;
    if (w < 300) scale = 4;
    else if (w < 600) scale = 3;
    else if (w < 1300) scale = 2;
    if ((long long)w * scale > 2600) scale = 1;
    if (scale < 1) scale = 1;
    ow = w * scale;
    oh = h * scale;
    if ((long long)ow * oh > 16000000LL)
    {
        scale = 1;
        ow = w; oh = h;
    }
    gray = (unsigned char *)malloc((size_t)w * (size_t)h);
    bin = (unsigned char *)malloc((size_t)ow * (size_t)oh);
    if (!gray || !bin)
    {
        free(gray);
        free(bin);
        return NULL;
    }
    for (y = 0; y < h; y++)
    {
        for (x = 0; x < w; x++)
        {
            const unsigned char *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
            int a = p[3];
            int r = (p[0] * a + 255 * (255 - a)) / 255;
            int g = (p[1] * a + 255 * (255 - a)) / 255;
            int b = (p[2] * a + 255 * (255 - a)) / 255;
            gray[(size_t)y * (size_t)w + (size_t)x] =
                (unsigned char)((r * 299 + g * 587 + b * 114) / 1000);
        }
    }
    total = w * h;
    mean = 0;
    for (x = 0; x < total; x++)
        mean += gray[x];
    if (total > 0 && mean / total < 128)
    {
        for (x = 0; x < total; x++)
            gray[x] = (unsigned char)(255 - gray[x]);
    }
    if (tall)
    {
        /* Tall move-list images: keep grayscale anti-aliasing and use
         * bilinear 2x upscaling.  Otsu binarization plus nearest-neighbour
         * scaling destroys the small text on these sheets. */
        int ow2, oh2;
        scale = (w < 1300 && (long long)w * 2 * h * 2 <= 16000000LL) ? 2 : 1;
        ow2 = w * scale;
        oh2 = h * scale;
        free(bin);
        bin = (unsigned char *)malloc((size_t)ow2 * (size_t)oh2);
        if (!bin)
        {
            free(gray);
            return NULL;
        }
        for (y = 0; y < oh2; y++)
        {
            int sy = (oh2 > 1) ? (int)(((long long)y * (h - 1) * 256) / (oh2 - 1)) : 0;
            int y0 = sy >> 8;
            int fy = sy & 255;
            int y1 = y0 + 1 < h ? y0 + 1 : h - 1;
            for (x = 0; x < ow2; x++)
            {
                int sx = (ow2 > 1) ? (int)(((long long)x * (w - 1) * 256) / (ow2 - 1)) : 0;
                int x0 = sx >> 8;
                int fx = sx & 255;
                int x1 = x0 + 1 < w ? x0 + 1 : w - 1;
                int v00, v10, v01, v11, top, bot, val;
                v00 = gray[(size_t)y0 * (size_t)w + (size_t)x0];
                v10 = gray[(size_t)y0 * (size_t)w + (size_t)x1];
                v01 = gray[(size_t)y1 * (size_t)w + (size_t)x0];
                v11 = gray[(size_t)y1 * (size_t)w + (size_t)x1];
                top = (v00 * (256 - fx) + v10 * fx) >> 8;
                bot = (v01 * (256 - fx) + v11 * fx) >> 8;
                val = (top * (256 - fy) + bot * fy) >> 8;
                bin[(size_t)y * (size_t)ow2 + (size_t)x] = (unsigned char)val;
            }
        }
        free(gray);
        *out_w = ow2;
        *out_h = oh2;
        return bin;
    }
    memset(hist, 0, sizeof(hist));
    for (x = 0; x < total; x++)
        hist[gray[x]]++;
    /* 64-bit sums and a double variance: a large image overflows int here */
    sum_all = 0;
    for (x = 0; x < 256; x++)
        sum_all += (long long)x * hist[x];
    sum_b = 0;
    w_b = 0;
    best_thr = 128;
    for (x = 0; x < 256; x++)
    {
        int w_f;
        long long m_b, m_f, dm;
        double between;
        w_b += hist[x];
        if (w_b == 0) continue;
        w_f = total - w_b;
        if (w_f == 0) break;
        sum_b += (long long)x * hist[x];
        m_b = sum_b / w_b;
        m_f = (sum_all - sum_b) / w_f;
        dm = m_b - m_f;
        between = (double)w_b * (double)w_f * (double)(dm * dm);
        if (between > max_var)
        {
            max_var = between;
            best_thr = x;
        }
    }
    thr = best_thr;
    for (y = 0; y < h; y++)
    {
        for (x = 0; x < w; x++)
        {
            unsigned char v = gray[(size_t)y * (size_t)w + (size_t)x] <= (unsigned char)thr ? 0 : 255;
            int dy, dx;
            for (dy = 0; dy < scale; dy++)
                for (dx = 0; dx < scale; dx++)
                    bin[(size_t)(y * scale + dy) * (size_t)ow + (size_t)(x * scale + dx)] = v;
        }
    }
    free(gray);
    *out_w = ow;
    *out_h = oh;
    return bin;
}

static int ocr_run_process(const char *exe, const char *cmdline, char *err, size_t err_cap)
{
#ifdef _WIN32
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE nul;
    DWORD code = 1;
    char *cmd = _strdup(cmdline);
    if (!cmd)
        return 0;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (nul != INVALID_HANDLE_VALUE)
    {
        si.dwFlags |= STARTF_USESTDHANDLES;
        si.hStdInput = nul;
        si.hStdOutput = nul;
        si.hStdError = nul;
    }
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
    {
        if (err && err_cap) snprintf(err, err_cap, "CreateProcess failed (%lu)", (unsigned long)GetLastError());
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        free(cmd);
        return 0;
    }
    WaitForSingleObject(pi.hProcess, 120000);
    if (!GetExitCodeProcess(pi.hProcess, &code))
        code = 1;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    free(cmd);
    if (code != 0 && err && err_cap) snprintf(err, err_cap, "tesseract exit %lu", (unsigned long)code);
    return code == 0;
#else
    char buf[4096];
    snprintf(buf, sizeof(buf), "%s 2>/dev/null", cmdline);
    (void)exe; (void)err; (void)err_cap;
    return system(buf) == 0;
#endif
}

typedef struct
{
    int left, top, width, height;
    double cy;
    char text[192];
} ocr_tsv_word;

typedef struct
{
    int left, right;
    char text[1024];
} ocr_tsv_seg;

typedef struct
{
    double cy;
    int h;
    int word_start, word_count;
    int seg_start, seg_count;
} ocr_tsv_line;

static int ocr_word_cmp_left(const void *a, const void *b)
{
    const ocr_tsv_word *wa = (const ocr_tsv_word *)a;
    const ocr_tsv_word *wb = (const ocr_tsv_word *)b;
    if (wa->left < wb->left) return -1;
    if (wa->left > wb->left) return 1;
    if (wa->top < wb->top) return -1;
    if (wa->top > wb->top) return 1;
    return 0;
}

static int ocr_word_cmp_cy(const void *a, const void *b)
{
    const ocr_tsv_word *wa = (const ocr_tsv_word *)a;
    const ocr_tsv_word *wb = (const ocr_tsv_word *)b;
    if (wa->cy < wb->cy) return -1;
    if (wa->cy > wb->cy) return 1;
    if (wa->left < wb->left) return -1;
    if (wa->left > wb->left) return 1;
    return 0;
}

static int ocr_int_cmp(const void *a, const void *b)
{
    int ia = *(const int *)a, ib = *(const int *)b;
    return (ia > ib) - (ia < ib);
}

static int ocr_tsv_parse_file(const char *path, ocr_state *st)
{
    FILE *f;
    char line[4096];
    ocr_tsv_word *words = NULL;
    int nwords = 0, cwords = 0;
    ocr_tsv_line *lines = NULL;
    int nlines = 0;
    ocr_tsv_seg *segs = NULL;
    int nsegs = 0, csegs = 0;
    int *lefts = NULL;
    int centers[8];
    int ncenters = 0;
    int i, j, l, max_right = 0, out_lines = 0;
    double prev_cy = 0.0;
    int have_prev = 0;

    f = fopen(path, "rb");
    if (!f) return 0;
    while (fgets(line, sizeof(line), f))
    {
        char *fields[16];
        int nf = 0;
        char *p = line;
        int level;
        if (!strncmp(line, "level\t", 6)) continue;
        fields[nf++] = p;
        while (*p && nf < 16)
        {
            if (*p == '\t')
            {
                *p = 0;
                fields[nf++] = p + 1;
            }
            p++;
        }
        if (nf < 12) continue;
        level = atoi(fields[0]);
        if (level != 5) continue;
        {
            size_t tl = strlen(fields[11]);
            while (tl > 0 && (fields[11][tl - 1] == '\n' || fields[11][tl - 1] == '\r' ||
                              fields[11][tl - 1] == ' '))
                fields[11][--tl] = 0;
            if (tl == 0) continue;
            if (nwords >= cwords)
            {
                int nc = cwords ? cwords * 2 : 1024;
                ocr_tsv_word *nw = (ocr_tsv_word *)realloc(words, (size_t)nc * sizeof(*nw));
                if (!nw) break;
                words = nw;
                cwords = nc;
            }
            {
                ocr_tsv_word *w = &words[nwords++];
                w->left = atoi(fields[6]);
                w->top = atoi(fields[7]);
                w->width = atoi(fields[8]);
                w->height = atoi(fields[9]);
                w->cy = w->top + w->height / 2.0;
                snprintf(w->text, sizeof(w->text), "%s", fields[11]);
            }
        }
    }
    fclose(f);
    if (nwords <= 0)
    {
        free(words);
        return 0;
    }
    qsort(words, (size_t)nwords, sizeof(*words), ocr_word_cmp_cy);

    lines = (ocr_tsv_line *)calloc((size_t)nwords, sizeof(*lines));
    if (!lines) { free(words); return 0; }
    for (i = 0; i < nwords; )
    {
        ocr_tsv_line *ln;
        int hh = words[i].height > 6 ? words[i].height : 6;
        int start = i;
        double cy_sum = words[i].cy;
        int cnt = 1;
        i++;
        while (i < nwords)
        {
            double d = words[i].cy - (cy_sum / cnt);
            if (d < 0) d = -d;
            if (d <= (hh * 0.55 > 6.0 ? hh * 0.55 : 6.0))
            {
                cy_sum += words[i].cy;
                cnt++;
                if (words[i].height > hh) hh = words[i].height;
                i++;
            }
            else break;
        }
        ln = &lines[nlines++];
        ln->cy = cy_sum / cnt;
        ln->h = hh;
        ln->word_start = start;
        ln->word_count = cnt;
        qsort(words + start, (size_t)cnt, sizeof(*words), ocr_word_cmp_left);
    }

    for (l = 0; l < nlines; l++)
    {
        ocr_tsv_line *ln = &lines[l];
        int s;
        int seg_start = nsegs;
        int seg_len = 0;
        int seg_left = 0, seg_right = 0;
        char segtext[1024];
        size_t su = 0;
        int lh = ln->h > 8 ? ln->h : 8;
        segtext[0] = 0;
        for (s = 0; s < ln->word_count; s++)
        {
            ocr_tsv_word *w = &words[ln->word_start + s];
            if (seg_len > 0)
            {
                int gap = w->left - seg_right;
                int thr = lh * 18 / 10;
                int split = 0;
                if (thr < 40) thr = 40;
                if (gap > thr) split = 1;
                if (!split && s > 0)
                {
                    ocr_tsv_word *pw = &words[ln->word_start + s - 1];
                    char plow[192];
                    size_t pi;
                    unsigned char nc = (unsigned char)w->text[0];
                    for (pi = 0; pw->text[pi] && pi + 1 < sizeof(plow); pi++)
                    {
                        unsigned char pc = (unsigned char)pw->text[pi];
                        plow[pi] = (char)((pc >= 'A' && pc <= 'Z') ? pc - 'A' + 'a' : pc);
                    }
                    plow[pi] = 0;
                    if ((isupper(nc) || (!isalnum(nc) && nc != ',' && nc != '.')) &&
                        (strstr(plow, "attack") || strstr(plow, "special") ||
                         strstr(plow, "jump") || strstr(plow, "kick") ||
                         strstr(plow, "punch") || strstr(plow, "running")))
                        split = 1;
                }
                if (split)
                {
                    while (su > 0 && segtext[su - 1] == ' ') segtext[--su] = 0;
                    if (nsegs >= csegs)
                    {
                        int nc = csegs ? csegs * 2 : 256;
                        ocr_tsv_seg *ns = (ocr_tsv_seg *)realloc(segs, (size_t)nc * sizeof(*ns));
                        if (!ns) break;
                        segs = ns;
                        csegs = nc;
                    }
                    segs[nsegs].left = seg_left;
                    segs[nsegs].right = seg_right;
                    snprintf(segs[nsegs].text, sizeof(segs[nsegs].text), "%s", segtext);
                    nsegs++;
                    seg_len++;
                    su = 0;
                    segtext[0] = 0;
                    seg_left = 0;
                    seg_right = 0;
                    seg_len = 0;
                }
            }
            if (seg_len == 0)
            {
                seg_left = w->left;
                seg_right = w->left + w->width;
                seg_len = 1;
            }
            else
            {
                size_t tl = strlen(w->text);
                int punct = tl > 0;
                size_t z;
                for (z = 0; z < tl; z++)
                    if (!strchr(".,;:!?)]}%", w->text[z])) { punct = 0; break; }
                if (punct && su > 0 && segtext[su - 1] == ' ')
                    segtext[--su] = 0;
                if (!punct && su > 0 && su + 1 < sizeof(segtext))
                    segtext[su++] = ' ';
                if (w->left + w->width > seg_right) seg_right = w->left + w->width;
            }
            if (su + strlen(w->text) + 2 < sizeof(segtext))
            {
                strcpy(segtext + su, w->text);
                su += strlen(w->text);
            }
        }
        if (seg_len > 0)
        {
            while (su > 0 && segtext[su - 1] == ' ') segtext[--su] = 0;
            if (su > 0)
            {
                if (nsegs >= csegs)
                {
                    int nc = csegs ? csegs * 2 : 256;
                    ocr_tsv_seg *ns = (ocr_tsv_seg *)realloc(segs, (size_t)nc * sizeof(*ns));
                    if (ns) { segs = ns; csegs = nc; }
                }
                if (nsegs < csegs)
                {
                    segs[nsegs].left = seg_left;
                    segs[nsegs].right = seg_right;
                    snprintf(segs[nsegs].text, sizeof(segs[nsegs].text), "%s", segtext);
                    nsegs++;
                    seg_len++;
                }
            }
        }
        ln->seg_start = seg_start;
        ln->seg_count = nsegs - seg_start;
    }

    for (i = 0; i < nsegs; i++)
        if (segs[i].right > max_right) max_right = segs[i].right;
    if (nsegs > 0)
    {
        int gap_thr = max_right * 4 / 100;
        if (gap_thr < 40) gap_thr = 40;
        lefts = (int *)malloc((size_t)nsegs * sizeof(int));
        if (lefts)
        {
            for (i = 0; i < nsegs; i++) lefts[i] = segs[i].left;
            qsort(lefts, (size_t)nsegs, sizeof(int), ocr_int_cmp);
            {
                int cl_sum = 0, cl_cnt = 0, prev = 0, have = 0;
                for (i = 0; i < nsegs; i++)
                {
                    if (have && lefts[i] - prev > gap_thr && ncenters < 8)
                    {
                        centers[ncenters++] = cl_cnt > 0 ? cl_sum / cl_cnt : prev;
                        cl_sum = 0; cl_cnt = 0;
                    }
                    cl_sum += lefts[i];
                    cl_cnt++;
                    prev = lefts[i];
                    have = 1;
                }
                if (cl_cnt > 0 && ncenters < 8)
                    centers[ncenters++] = cl_sum / cl_cnt;
            }
            free(lefts);
        }
    }
    if (ncenters <= 0)
    {
        centers[0] = 0;
        ncenters = 1;
    }

    for (l = 0; l < nlines; l++)
    {
        ocr_tsv_line *ln = &lines[l];
        char cols[8][2048];
        int maxc = -1;
        char outline[16384];
        size_t ou = 0;
        memset(cols, 0, sizeof(cols));
        for (j = 0; j < ln->seg_count; j++)
        {
            int idx = ln->seg_start + j;
            int ci = 0, bestd = 0x7fffffff;
            for (i = 0; i < ncenters; i++)
            {
                int d = segs[idx].left - centers[i];
                if (d < 0) d = -d;
                if (d < bestd) { bestd = d; ci = i; }
            }
            if (ci > 7) ci = 7;
            if (cols[ci][0])
            {
                size_t cl = strlen(cols[ci]);
                if (cl + strlen(segs[idx].text) + 2 < sizeof(cols[ci]))
                {
                    cols[ci][cl++] = ' ';
                    strcpy(cols[ci] + cl, segs[idx].text);
                }
            }
            else
                snprintf(cols[ci], sizeof(cols[ci]), "%s", segs[idx].text);
            if (ci > maxc) maxc = ci;
        }
        if (maxc < 0) continue;
        while (maxc > 0 && !cols[maxc][0]) maxc--;
        for (i = 0; i <= maxc; i++)
        {
            if (i > 0 && ou + 1 < sizeof(outline)) outline[ou++] = '\t';
            if (cols[i][0])
            {
                size_t cl = strlen(cols[i]);
                if (ou + cl + 1 < sizeof(outline))
                {
                    memcpy(outline + ou, cols[i], cl);
                    ou += cl;
                }
            }
        }
        while (ou > 0 && (outline[ou - 1] == '\t' || outline[ou - 1] == ' ')) ou--;
        outline[ou] = 0;
        if (!outline[0]) continue;
        if (have_prev)
        {
            int lh = ln->h > 10 ? ln->h : 10;
            if (ln->cy - prev_cy > lh * 2.6)
                ocr_append_text(st, "");
        }
        ocr_append_text(st, outline);
        prev_cy = ln->cy;
        have_prev = 1;
        out_lines++;
    }
    free(words);
    free(lines);
    free(segs);
    if (out_lines > 0)
    {
        st->ok_frames++;
        return 1;
    }
    return 0;
}

static int ocr_process_frame(ocr_state *st, const unsigned char *rgba, int w, int h,
                             int tall)
{
    int ow = 0, oh = 0;
    unsigned char *bin = ocr_preprocess(rgba, w, h, &ow, &oh, tall);
    char png[1200], base[1200], tsv[1300], cmd[4096], err[256];
    int ok = 0;

    st->frames++;
    if (!bin || ow <= 0 || oh <= 0)
    {
        free(bin);
        return 0;
    }
    st->counter++;
    snprintf(png, sizeof(png), "%s/f_%d_%d.png", st->temp_dir, (int)ocr_getpid(), st->counter);
    snprintf(base, sizeof(base), "%s/o_%d_%d", st->temp_dir, (int)ocr_getpid(), st->counter);
    snprintf(tsv, sizeof(tsv), "%s.tsv", base);
    if (!stbi_write_png(png, ow, oh, 1, bin, ow))
    {
        free(bin);
        return 0;
    }
    free(bin);
    if (st->tessdata[0])
        snprintf(cmd, sizeof(cmd),
                 "\"%s\" \"%s\" \"%s\" --tessdata-dir \"%s\" -l %s --psm %d tsv",
                 st->exe, png, base, st->tessdata, st->langs, tall ? 6 : 3);
    else
        snprintf(cmd, sizeof(cmd),
                 "\"%s\" \"%s\" \"%s\" -l %s --psm %d tsv",
                 st->exe, png, base, st->langs, tall ? 6 : 3);
    err[0] = 0;
    if (ocr_run_process(st->exe, cmd, err, sizeof(err)))
    {
        ok = ocr_tsv_parse_file(tsv, st);
    }
    remove(png);
    remove(tsv);
    return ok;
}

static void ocr_collect_frame(const unsigned char *rgba, int w, int h,
                              int index, void *user)
{
    ocr_state *st = (ocr_state *)user;
    int i, pick = 0;
    if (st->failed)
        return;
    if (st->gif_nsel > 0)
    {
        for (i = 0; i < st->gif_nsel; i++)
            if (st->gif_sel[i] == index) { pick = 1; break; }
    }
    else
        pick = 1;
    if (pick)
        ocr_process_frame(st, rgba, w, h, 0);
}

int gi_ocr_image_bytes(const unsigned char *data, size_t len,
                       char **text_out, int *frames_out, int *ok_frames_out)
{
    ocr_state st;
    char tmp_root[1024];
    int decoded = 0;

    if (text_out) *text_out = NULL;
    if (frames_out) *frames_out = 0;
    if (ok_frames_out) *ok_frames_out = 0;
    if (!data || len < 4 || !text_out)
        return 0;

    memset(&st, 0, sizeof(st));
    if (!ocr_find_tess(st.exe, sizeof(st.exe), st.tessdata, sizeof(st.tessdata)))
        return 0;
    snprintf(st.langs, sizeof(st.langs), "%s",
             ocr_override_langs[0] ? ocr_override_langs : gi_ocr_lang_string());
    {
        const char *env = getenv("TEMP");
        if (!env || !env[0]) env = getenv("TMP");
        if (!env || !env[0]) env = ".";
        snprintf(tmp_root, sizeof(tmp_root), "%s/romsetbor_gameinfo_ocr_%d", env, (int)ocr_getpid());
#ifdef _WIN32
        _mkdir(tmp_root);
#else
        mkdir(tmp_root, 0777);
#endif
        snprintf(st.temp_dir, sizeof(st.temp_dir), "%s", tmp_root);
    }

    if (len >= 6 && (!memcmp(data, "GIF87a", 6) || !memcmp(data, "GIF89a", 6)))
    {
        int gif_frames = 0;
        int total = gif_count_frames(data, len);
        int cap;
        st.gif_total = total;
        st.gif_nsel = 0;
        if (total > 0)
        {
            cap = total <= 24 ? total : (total <= 150 ? 12 : (total <= 300 ? 18 : 24));
            if (cap > 32) cap = 32;
            if (cap >= total)
            {
                int k;
                for (k = 0; k < total && k < 32; k++)
                    st.gif_sel[st.gif_nsel++] = k;
            }
            else
            {
                int k, last = -1;
                for (k = 0; k < cap; k++)
                {
                    int idx = (int)((long long)k * (total - 1) / (cap - 1));
                    if (idx != last && st.gif_nsel < 32)
                    {
                        st.gif_sel[st.gif_nsel++] = idx;
                        last = idx;
                    }
                }
            }
        }
        decoded = gif_decode(data, len, ocr_collect_frame, &st, &gif_frames, NULL, NULL);
    }
    else
    {
        int w = 0, h = 0, comp = 0;
        unsigned char *rgba = stbi_load_from_memory(data, (int)len, &w, &h, &comp, 4);
        if (rgba && w > 0 && h > 0)
        {
            if (h > 4200)
            {
                int y = 0;
                int tile_h = 2000;
                int overlap = 150;
                while (y < h)
                {
                    int th = h - y;
                    if (th > tile_h) th = tile_h;
                    if (h - (y + th) > 0 && h - (y + th) < overlap) th = h - y;
                    {
                        unsigned char *tile = (unsigned char *)malloc((size_t)w * (size_t)th * 4);
                        if (tile)
                        {
                            memcpy(tile, rgba + (size_t)y * (size_t)w * 4,
                                   (size_t)w * (size_t)th * 4);
                            ocr_process_frame(&st, tile, w, th, 1);
                            free(tile);
                        }
                    }
                    if (y + th >= h) break;
                    y += th - overlap;
                }
            }
            else
                ocr_process_frame(&st, rgba, w, h, 0);
            decoded = 1;
            stbi_image_free(rgba);
        }
    }

    st.text = (char *)realloc(st.text, st.text_len + 1);
    if (st.text)
        st.text[st.text_len] = 0;
    else
    {
        st.text = (char *)calloc(1, 1);
    }
    *text_out = st.text;
    if (frames_out) *frames_out = st.frames;
    if (ok_frames_out) *ok_frames_out = st.ok_frames;
    return decoded;
}
