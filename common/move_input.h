/*
 * RomsetBOR - shared OpenBOR move-input token parsing and formatting.
 *
 * Used by common/fb_macros_impl.h (macro sequences), the in-game move list
 * and the game-info extractor (pak `com` lines and documented move lists).
 * Pure C, header-only static helpers so every engine can include it without
 * affecting the per-engine partial link.
 */

#ifndef OB_MOVE_INPUT_H
#define OB_MOVE_INPUT_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>

/* Direction semantics; values match the FB_MD_* bits used by the macro
 * player so callers can copy them directly. */
#define MI_MD_UP    0x01u
#define MI_MD_DOWN  0x02u
#define MI_MD_FWD   0x04u
#define MI_MD_BACK  0x08u
#define MI_MD_LEFT  0x10u
#define MI_MD_RIGHT 0x20u

/* Button semantic bits (engine independent; fb_macros_impl maps them to the
 * selected OpenBOR build's FLAG_* values). */
#define MI_BTN_A      (1ULL << 0)
#define MI_BTN_A2     (1ULL << 1)
#define MI_BTN_A3     (1ULL << 2)
#define MI_BTN_A4     (1ULL << 3)
#define MI_BTN_J      (1ULL << 4)
#define MI_BTN_S      (1ULL << 5)
#define MI_BTN_START  (1ULL << 6)

typedef struct
{
    unsigned dir_sem;
    uint64_t btn;
    int neutral;
} mi_step;

static void mi_copy_trim(const char *in, char *out, size_t cap)
{
    size_t len = 0;
    if (!out || !cap)
        return;
    out[0] = 0;
    if (!in)
        return;
    while (*in && isspace((unsigned char)*in))
        in++;
    while (*in && len + 1 < cap)
        out[len++] = *in++;
    while (len > 0 && isspace((unsigned char)out[len - 1]))
        len--;
    out[len] = 0;
}

/* Parse a single token part (never contains '+').  Returns 1 on success,
 * 0 when the token is unknown.  Neutral tokens ('-', NONE, NEUTRAL, N) return
 * 1 with neutral=1 and no bits set. */
static int mi_parse_token_part(const char *raw, unsigned *dir_sem, uint64_t *btn)
{
    char tok[40];
    size_t i;
    unsigned d = 0;
    uint64_t b = 0;

    mi_copy_trim(raw, tok, sizeof(tok));
    if (!tok[0])
        return 0;
    for (i = 0; tok[i]; i++)
        tok[i] = (char)toupper((unsigned char)tok[i]);

    if (strcmp(tok, "-") == 0 || strcmp(tok, "NONE") == 0 ||
        strcmp(tok, "NEUTRAL") == 0 || strcmp(tok, "N") == 0)
    {
        if (dir_sem) *dir_sem |= 0;
        if (btn) *btn |= 0;
        return 1;
    }
    if (strcmp(tok, "U") == 0 || strcmp(tok, "UP") == 0) { d |= MI_MD_UP; }
    else if (strcmp(tok, "D") == 0 || strcmp(tok, "DOWN") == 0) { d |= MI_MD_DOWN; }
    else if (strcmp(tok, "F") == 0 || strcmp(tok, "FORWARD") == 0) { d |= MI_MD_FWD; }
    else if (strcmp(tok, "B") == 0 || strcmp(tok, "BACK") == 0 || strcmp(tok, "BACKWARD") == 0) { d |= MI_MD_BACK; }
    else if (strcmp(tok, "L") == 0 || strcmp(tok, "LEFT") == 0) { d |= MI_MD_LEFT; }
    else if (strcmp(tok, "R") == 0 || strcmp(tok, "RIGHT") == 0) { d |= MI_MD_RIGHT; }
    else if (strcmp(tok, "UF") == 0 || strcmp(tok, "UPF") == 0 || strcmp(tok, "UPFWD") == 0) { d |= MI_MD_UP | MI_MD_FWD; }
    else if (strcmp(tok, "UB") == 0 || strcmp(tok, "UPB") == 0 || strcmp(tok, "UPBACK") == 0) { d |= MI_MD_UP | MI_MD_BACK; }
    else if (strcmp(tok, "DF") == 0 || strcmp(tok, "DOWNF") == 0 || strcmp(tok, "DOWNFWD") == 0) { d |= MI_MD_DOWN | MI_MD_FWD; }
    else if (strcmp(tok, "DB") == 0 || strcmp(tok, "DOWNB") == 0 || strcmp(tok, "DOWNBACK") == 0) { d |= MI_MD_DOWN | MI_MD_BACK; }
    else if (strcmp(tok, "UL") == 0) { d |= MI_MD_UP | MI_MD_LEFT; }
    else if (strcmp(tok, "UR") == 0) { d |= MI_MD_UP | MI_MD_RIGHT; }
    else if (strcmp(tok, "DL") == 0) { d |= MI_MD_DOWN | MI_MD_LEFT; }
    else if (strcmp(tok, "DR") == 0) { d |= MI_MD_DOWN | MI_MD_RIGHT; }
    else if (strcmp(tok, "A") == 0 || strcmp(tok, "A1") == 0 ||
             strcmp(tok, "ATTACK") == 0 || strcmp(tok, "ATTACK1") == 0 ||
             strcmp(tok, "PUNCH") == 0 || strcmp(tok, "ATK") == 0)
    { b |= MI_BTN_A; }
    else if (strcmp(tok, "A2") == 0 || strcmp(tok, "ATTACK2") == 0 ||
             strcmp(tok, "KICK") == 0)
    { b |= MI_BTN_A2; }
    else if (strcmp(tok, "A3") == 0 || strcmp(tok, "ATTACK3") == 0)
    { b |= MI_BTN_A3; }
    else if (strcmp(tok, "A4") == 0 || strcmp(tok, "ATTACK4") == 0)
    { b |= MI_BTN_A4; }
    else if (strcmp(tok, "J") == 0 || strcmp(tok, "JUMP") == 0)
    { b |= MI_BTN_J; }
    else if (strcmp(tok, "S") == 0 || strcmp(tok, "SP") == 0 ||
             strcmp(tok, "SPECIAL") == 0 || strcmp(tok, "K") == 0)
    { b |= MI_BTN_S; }
    else if (strcmp(tok, "ST") == 0 || strcmp(tok, "START") == 0)
    { b |= MI_BTN_START; }
    else
        return 0;

    if (dir_sem) *dir_sem |= d;
    if (btn) *btn |= b;
    return 1;
}

/* Parse a full step that may contain '+' chords; empty/neutral steps are
 * accepted with neutral=1. */
static int mi_parse_step(const char *text, mi_step *out)
{
    char work[128], part[48];
    size_t i, n, start;
    mi_step st;

    if (!out)
        return 0;
    memset(&st, 0, sizeof(st));
    memset(out, 0, sizeof(*out));
    if (!text)
        text = "";
    mi_copy_trim(text, work, sizeof(work));
    if (!work[0])
    {
        out->neutral = 1;
        return 0;
    }
    n = strlen(work);
    start = 0;
    for (i = 0; i <= n; i++)
    {
        if (i == n || work[i] == '+')
        {
            size_t len = i - start;
            unsigned d = 0;
            uint64_t b = 0;
            if (len == 0 || len >= sizeof(part))
                return 0;
            memcpy(part, work + start, len);
            part[len] = 0;
            if (!mi_parse_token_part(part, &d, &b))
                return 0;
            st.dir_sem |= d;
            st.btn |= b;
            if (d == 0 && b == 0)
                st.neutral = 1;
            start = i + 1;
        }
    }
    out->dir_sem = st.dir_sem;
    out->btn = st.btn;
    out->neutral = st.neutral && st.dir_sem == 0 && st.btn == 0;
    return 1;
}

static void mi_dir_token(unsigned d, char *out, size_t cap)
{
    if (!out || !cap)
        return;
    if (d == (MI_MD_UP | MI_MD_FWD)) snprintf(out, cap, "UF");
    else if (d == (MI_MD_UP | MI_MD_BACK)) snprintf(out, cap, "UB");
    else if (d == (MI_MD_DOWN | MI_MD_FWD)) snprintf(out, cap, "DF");
    else if (d == (MI_MD_DOWN | MI_MD_BACK)) snprintf(out, cap, "DB");
    else if (d == (MI_MD_UP | MI_MD_LEFT)) snprintf(out, cap, "UL");
    else if (d == (MI_MD_UP | MI_MD_RIGHT)) snprintf(out, cap, "UR");
    else if (d == (MI_MD_DOWN | MI_MD_LEFT)) snprintf(out, cap, "DL");
    else if (d == (MI_MD_DOWN | MI_MD_RIGHT)) snprintf(out, cap, "DR");
    else if (d == MI_MD_UP) snprintf(out, cap, "U");
    else if (d == MI_MD_DOWN) snprintf(out, cap, "D");
    else if (d == MI_MD_FWD) snprintf(out, cap, "F");
    else if (d == MI_MD_BACK) snprintf(out, cap, "B");
    else if (d == MI_MD_LEFT) snprintf(out, cap, "L");
    else if (d == MI_MD_RIGHT) snprintf(out, cap, "R");
    else out[0] = 0;
}

static void mi_btn_token(uint64_t b, char *out, size_t cap)
{
    static const struct { uint64_t bit; const char *name; } list[] = {
        { MI_BTN_A, "A" }, { MI_BTN_A2, "A2" }, { MI_BTN_A3, "A3" },
        { MI_BTN_A4, "A4" }, { MI_BTN_J, "J" }, { MI_BTN_S, "S" },
        { MI_BTN_START, "START" }
    };
    size_t used = 0, i;
    if (!out || !cap)
        return;
    out[0] = 0;
    for (i = 0; i < sizeof(list) / sizeof(list[0]); i++)
    {
        if (!(b & list[i].bit))
            continue;
        if (used + strlen(list[i].name) + 2 >= cap)
            break;
        if (used)
            out[used++] = '+';
        used += (size_t)snprintf(out + used, cap - used, "%s", list[i].name);
    }
}

/* Canonicalise one step token (with optional '+' chords) to the compact
 * uppercase form used in info.json `input` and macro sequences. */
static int mi_step_canonical(const char *raw, char *out, size_t cap)
{
    char work[128], part[48], canon[160];
    size_t i, n, start, used = 0;
    int any = 0;

    if (!out || cap == 0)
        return 0;
    out[0] = 0;
    mi_copy_trim(raw, work, sizeof(work));
    if (!work[0])
        return 0;
    if (strcmp(work, "-") == 0 || !strcasecmp(work, "NEUTRAL") ||
        !strcasecmp(work, "NONE") || !strcasecmp(work, "N"))
    {
        snprintf(out, cap, "-");
        return 1;
    }
    n = strlen(work);
    start = 0;
    canon[0] = 0;
    for (i = 0; i <= n; i++)
    {
        if (i == n || work[i] == '+')
        {
            size_t len = i - start;
            unsigned d = 0;
            uint64_t b = 0;
            char dt[16], bt[48];
            if (len == 0 || len >= sizeof(part))
                return 0;
            memcpy(part, work + start, len);
            part[len] = 0;
            if (!mi_parse_token_part(part, &d, &b))
                return 0;
            if (!d && !b)
            {
                start = i + 1;
                continue;
            }
            mi_dir_token(d, dt, sizeof(dt));
            mi_btn_token(b, bt, sizeof(bt));
            if (used && used + 2 < sizeof(canon)) canon[used++] = '+';
            if (dt[0])
            {
                if (used + strlen(dt) + 2 >= sizeof(canon)) return 0;
                used += (size_t)snprintf(canon + used, sizeof(canon) - used, "%s", dt);
                if (bt[0] && used + 2 < sizeof(canon)) canon[used++] = '+';
            }
            if (bt[0])
            {
                if (used + strlen(bt) + 2 >= sizeof(canon)) return 0;
                used += (size_t)snprintf(canon + used, sizeof(canon) - used, "%s", bt);
            }
            any = 1;
            start = i + 1;
        }
    }
    if (!any)
        return 0;
    snprintf(out, cap, "%s", canon);
    return 1;
}

/* Normalise a whitespace/comma separated engine input sequence ("com" body
 * without the trailing animation) to "D F A" style. */
static int mi_normalize_input(const char *raw, char *out, size_t cap)
{
    char work[512], *tok, *save = NULL, part[160];
    size_t used = 0;
    int any = 0;

    if (!out || cap == 0)
        return 0;
    out[0] = 0;
    if (!raw)
        return 0;
    snprintf(work, sizeof(work), "%s", raw);
    for (tok = strtok_r(work, " \t\r\n,;|", &save); tok;
         tok = strtok_r(NULL, " \t\r\n,;|", &save))
    {
        if (!tok[0])
            continue;
        if (!mi_step_canonical(tok, part, sizeof(part)))
            continue;
        if (!strcmp(part, "-"))
            continue;
        if (used + strlen(part) + 2 >= cap)
            break;
        if (used)
            out[used++] = ' ';
        used += (size_t)snprintf(out + used, cap - used, "%s", part);
        any = 1;
    }
    return any;
}

/* Display form: arrows for directions, concatenated buttons ("D F A" ->
 * "↓→A", "F F A" -> "→→A"). */
static void mi_input_display(const char *input, char *out, size_t cap)
{
    char work[512], *step, *save = NULL, part[64], disp[64];
    size_t used = 0;

    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (!input)
        return;
    snprintf(work, sizeof(work), "%s", input);
    for (step = strtok_r(work, " \t\r\n,;|", &save); step;
         step = strtok_r(NULL, " \t\r\n,;|", &save))
    {
        char chord[64];
        size_t cu = 0;
        char *p, *psave = NULL;
        chord[0] = 0;
        snprintf(part, sizeof(part), "%s", step);
        for (p = strtok_r(part, "+", &psave); p; p = strtok_r(NULL, "+", &psave))
        {
            mi_step st;
            if (!mi_parse_step(p, &st))
                continue;
            if (st.dir_sem)
            {
                switch (st.dir_sem)
                {
                case MI_MD_UP: snprintf(disp, sizeof(disp), "\xE2\x86\x91"); break;
                case MI_MD_DOWN: snprintf(disp, sizeof(disp), "\xE2\x86\x93"); break;
                case MI_MD_FWD: snprintf(disp, sizeof(disp), "\xE2\x86\x92"); break;
                case MI_MD_BACK: snprintf(disp, sizeof(disp), "\xE2\x86\x90"); break;
                case MI_MD_LEFT: snprintf(disp, sizeof(disp), "\xE2\x86\x90"); break;
                case MI_MD_RIGHT: snprintf(disp, sizeof(disp), "\xE2\x86\x92"); break;
                case (MI_MD_DOWN | MI_MD_FWD): snprintf(disp, sizeof(disp), "\xE2\x86\x98"); break;
                case (MI_MD_DOWN | MI_MD_BACK): snprintf(disp, sizeof(disp), "\xE2\x86\x99"); break;
                case (MI_MD_UP | MI_MD_FWD): snprintf(disp, sizeof(disp), "\xE2\x86\x97"); break;
                case (MI_MD_UP | MI_MD_BACK): snprintf(disp, sizeof(disp), "\xE2\x86\x96"); break;
                default: disp[0] = 0; break;
                }
            }
            else
            {
                char bt[48];
                mi_btn_token(st.btn, bt, sizeof(bt));
                snprintf(disp, sizeof(disp), "%s", bt);
            }
            if (disp[0] && cu + strlen(disp) + 2 < sizeof(chord))
            {
                if (cu) chord[cu++] = '+';
                cu += (size_t)snprintf(chord + cu, sizeof(chord) - cu, "%s", disp);
            }
        }
        if (chord[0] && used + strlen(chord) + 2 < cap)
            used += (size_t)snprintf(out + used, cap - used, "%s", chord);
    }
}

/* Generic label used when a pak move has no documented name. */
static void mi_auto_label(const char *move_id, const char *input_display,
                          char *out, size_t cap)
{
    char base[96];
    const char *id = move_id ? move_id : "";
    const char *num = NULL;
    size_t i;

    if (!out || cap == 0)
        return;
    out[0] = 0;
    if (!strncasecmp(id, "freespecial", 11))
    {
        num = id + 11;
        if (num[0] && num[0] >= '0' && num[0] <= '9')
            snprintf(base, sizeof(base), "Special %ld", strtol(num, NULL, 10));
        else
            snprintf(base, sizeof(base), "Special");
    }
    else if (!strncasecmp(id, "special", 7))
    {
        num = id + 7;
        if (num[0] && num[0] >= '0' && num[0] <= '9')
            snprintf(base, sizeof(base), "Special %ld", strtol(num, NULL, 10));
        else
            snprintf(base, sizeof(base), "Special");
    }
    else if (!strncasecmp(id, "attack", 6))
    {
        num = id + 6;
        if (num[0] && num[0] >= '0' && num[0] <= '9')
            snprintf(base, sizeof(base), "Attack %ld", strtol(num, NULL, 10));
        else
            snprintf(base, sizeof(base), "Attack");
    }
    else
    {
        snprintf(base, sizeof(base), "%s", id[0] ? id : "Move");
        if (base[0] >= 'a' && base[0] <= 'z')
            base[0] = (char)(base[0] - 'a' + 'A');
        for (i = 1; base[i]; i++)
            if (base[i - 1] == ' ' || base[i - 1] == '_')
                base[i] = (char)toupper((unsigned char)base[i]);
    }
    if (input_display && input_display[0])
        snprintf(out, cap, "%s (%s)", base, input_display);
    else
        snprintf(out, cap, "%s", base);
}

#endif /* OB_MOVE_INPUT_H */
