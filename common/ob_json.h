/*
 * RomsetBOR - shared JSON string escaping.
 *
 * Game files may hold names in any code page (for example GBK), so the output
 * is made valid UTF-8 here: well-formed UTF-8 is kept as it is and every other
 * byte 0x80-0xFF is written as \u00XX (Latin-1 mapping), so nothing is lost.
 */
#ifndef OB_JSON_H
#define OB_JSON_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Which control characters get a short escape; the others are \u00XX. */
#define OB_JSON_PLAIN 0
#define OB_JSON_NRT   1     /* \n \r \t */
#define OB_JSON_BF    2     /* \b \f */

/* Length of the well-formed UTF-8 sequence at s (2-4), or 0. */
static inline size_t ob_json_utf8_len(const unsigned char *s)
{
    unsigned char c = s[0], lo = 0x80, hi = 0xBF;
    size_t n, i;

    if (c >= 0xC2 && c <= 0xDF)
        n = 2;
    else if (c >= 0xE0 && c <= 0xEF)
    {
        n = 3;
        if (c == 0xE0) lo = 0xA0;           /* overlong */
        if (c == 0xED) hi = 0x9F;           /* surrogates */
    }
    else if (c >= 0xF0 && c <= 0xF4)
    {
        n = 4;
        if (c == 0xF0) lo = 0x90;           /* overlong */
        if (c == 0xF4) hi = 0x8F;           /* above U+10FFFF */
    }
    else
        return 0;
    if (s[1] < lo || s[1] > hi)
        return 0;
    for (i = 2; i < n; i++)
        if ((s[i] & 0xC0) != 0x80)
            return 0;
    return n;
}

/* Escapes the next character of s into unit; returns the input bytes used. */
static inline size_t ob_json_unit(const unsigned char *s, int style, char unit[8])
{
    unsigned char c = *s;
    char e = 0;
    size_t n;

    if (c == '"' || c == '\\')
        e = (char)c;
    else if (style & OB_JSON_NRT)
        e = c == '\n' ? 'n' : c == '\r' ? 'r' : c == '\t' ? 't' : 0;
    if (!e && (style & OB_JSON_BF))
        e = c == '\b' ? 'b' : c == '\f' ? 'f' : 0;
    if (e)
    {
        unit[0] = '\\';
        unit[1] = e;
        unit[2] = 0;
        return 1;
    }
    if (c >= 0x20 && c < 0x80)
    {
        unit[0] = (char)c;
        unit[1] = 0;
        return 1;
    }
    n = c >= 0x80 ? ob_json_utf8_len(s) : 0;
    if (n)
    {
        memcpy(unit, s, n);
        unit[n] = 0;
        return n;
    }
    snprintf(unit, 8, "\\u%04x", (unsigned)c);
    return 1;
}

/* String body without quotes. A full buffer ends before a whole character. */
static inline void ob_json_escape(const char *in, char *out, size_t cap, int style)
{
    const unsigned char *p = (const unsigned char *)(in ? in : "");
    size_t used = 0;
    char unit[8];

    if (!out || cap == 0)
        return;
    while (*p)
    {
        size_t n = ob_json_unit(p, style, unit);
        size_t len = strlen(unit);
        if (used + len >= cap)
            break;
        memcpy(out + used, unit, len);
        used += len;
        p += n;
    }
    out[used] = 0;
}

/* Quoted string. */
static inline void ob_json_write(FILE *f, const char *s, int style)
{
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    char unit[8];

    fputc('"', f);
    while (*p)
    {
        p += ob_json_unit(p, style, unit);
        fputs(unit, f);
    }
    fputc('"', f);
}

/* For keys copied back from our own JSON by another program: UTF-8 text made
 * only of U+0000-U+00FF becomes the original bytes. Returns 1 when out differs
 * from in. */
static inline int ob_json_latin1_bytes(const char *in, char *out, size_t cap)
{
    const unsigned char *p = (const unsigned char *)(in ? in : "");
    size_t used = 0;
    int changed = 0;

    if (!out || cap == 0)
        return 0;
    while (*p && used + 1 < cap)
    {
        if (*p < 0x80)
            out[used++] = (char)*p++;
        else if ((*p == 0xC2 || *p == 0xC3) && (p[1] & 0xC0) == 0x80)
        {
            out[used++] = (char)(((*p & 3) << 6) | (p[1] & 0x3F));
            p += 2;
            changed = 1;
        }
        else
            break;
    }
    out[used] = 0;
    return changed && !*p;
}

#endif
