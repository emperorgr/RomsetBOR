/*
 * FartsBOR - per-engine move-list getter for the F1 overlay.
 *
 * Included by an engine's libretro/glue.c after that engine's openbor.h.
 * The engine structures are close enough across builds that one implementation
 * covers 3711/4153/6391/7555/7735/8025; unknown builds simply do not include
 * this header and the host reports "not available".
 */

#ifndef OB_MOVE_LIST_H
#define OB_MOVE_LIST_H

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef OB_ENGINE_ID
#error OB_ENGINE_ID is required for the move-list getter
#endif

#ifndef OB_ENGINE_NUM
#define OB_ENGINE_NUM 0
#endif

/* defined in the engine's openbor.c; hidden per engine by the partial link */
extern s_player player[MAX_PLAYERS];

static const char *ob_move_anim_name(int anim)
{
    switch (anim)
    {
    case ANI_FREESPECIAL:  return "freespecial";
    case ANI_FREESPECIAL2: return "freespecial2";
    case ANI_FREESPECIAL3: return "freespecial3";
    case ANI_FREESPECIAL4: return "freespecial4";
    case ANI_FREESPECIAL5: return "freespecial5";
    case ANI_FREESPECIAL6: return "freespecial6";
    case ANI_FREESPECIAL7: return "freespecial7";
    case ANI_FREESPECIAL8: return "freespecial8";
    case ANI_SPECIAL:      return "special";
    case ANI_SPECIAL2:     return "special2";
    case ANI_ATTACK1:      return "attack1";
    case ANI_ATTACK2:      return "attack2";
    case ANI_ATTACK3:      return "attack3";
    case ANI_ATTACK4:      return "attack4";
    case ANI_JUMP:         return "jump";
    default:               return NULL;
    }
}

static uint64_t ob_move_step_mask(const s_com *c, int i)
{
#if OB_ENGINE_NUM == 8025
    uint64_t m = c->input[i].press;
    if (!m)
        m = c->input[i].hold;
    return m;
#else
    return (uint64_t)(uint32_t)c->input[i];
#endif
}

static void ob_move_append(char *buf, int size, int *used, const char *text)
{
    int n;
    if (*used >= size - 1)
        return;
    n = snprintf(buf + *used, (size_t)(size - *used), "%s", text);
    if (n > 0)
    {
        *used += n;
        if (*used >= size)
            *used = size - 1;
    }
}

static void ob_move_add(char *buf, int size, int *used, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (*used >= size - 1)
        return;
    va_start(ap, fmt);
    n = vsnprintf(buf + *used, (size_t)(size - *used), fmt, ap);
    va_end(ap);
    if (n > 0)
    {
        *used += n;
        if (*used >= size)
            *used = size - 1;
    }
}

static void ob_move_mask_text(uint64_t mask, char *out, size_t size)
{
    static const struct { uint64_t flag; const char *name; } tokens[] = {
        { (uint64_t)FLAG_MOVEUP,    "U" },
        { (uint64_t)FLAG_MOVEDOWN,  "D" },
        { (uint64_t)FLAG_MOVELEFT,  "L" },
        { (uint64_t)FLAG_MOVERIGHT, "R" },
        { (uint64_t)FLAG_FORWARD,   "F" },
        { (uint64_t)FLAG_BACKWARD,  "B" },
        { (uint64_t)FLAG_ATTACK,    "A" },
        { (uint64_t)FLAG_ATTACK2,   "A2" },
        { (uint64_t)FLAG_ATTACK3,   "A3" },
        { (uint64_t)FLAG_ATTACK4,   "A4" },
        { (uint64_t)FLAG_JUMP,      "J" },
        { (uint64_t)FLAG_SPECIAL,   "S" },
    };
    size_t n = 0, i;

    if (!size)
        return;
    out[0] = 0;
    for (i = 0; i < sizeof(tokens) / sizeof(tokens[0]); i++)
    {
        if (!(mask & tokens[i].flag))
            continue;
        n += (size_t)snprintf(out + n, size - n, "%s%s", n ? "+" : "",
                              tokens[i].name);
        if (n >= size)
            break;
    }
    if (!out[0])
        snprintf(out, size, "?");
}

static int glue_get_moves(int port, char *buf, int size)
{
    entity *ent;
    s_model *model;
    int i, used = 0;

    if (!buf || size <= 0)
        return 0;
    buf[0] = 0;
    if (port < 0 || port >= MAX_PLAYERS)
        return 0;
    ent = player[port].ent;
    if (!ent)
        return 0;
    model = ent->model ? ent->model : ent->defaultmodel;
    if (!model)
        return 0;

    ob_move_add(buf, size, &used, "Player %d: %s\n", port + 1,
                model->name && model->name[0] ? model->name : "?");

    if (model->special && model->specials_loaded > 0)
    {
        ob_move_add(buf, size, &used, "\nCommands (com / freespecial):\n");
        for (i = 0; i < model->specials_loaded && used < size - 40; i++)
        {
            const s_com *c = &model->special[i];
            const char *aname;
            char seq[256];
            char part[64];
            int s, steps, seqused = 0;

            steps = c->steps;
            if (steps <= 0)
                steps = 1;
            if (steps > MAX_SPECIAL_INPUTS - 3)
                steps = MAX_SPECIAL_INPUTS - 3;
            seq[0] = 0;
            for (s = 0; s < steps; s++)
            {
                ob_move_mask_text(ob_move_step_mask(c, s), part, sizeof(part));
                seqused += snprintf(seq + seqused, sizeof(seq) - (size_t)seqused,
                                    "%s%s", seqused ? "," : "", part);
                if (seqused >= (int)sizeof(seq) - 2)
                    break;
            }
            aname = ob_move_anim_name(c->anim);
            if (aname)
                ob_move_add(buf, size, &used, "  %d. %s -> %s\n",
                            i + 1, seq, aname);
            else
                ob_move_add(buf, size, &used, "  %d. %s -> anim %d\n",
                            i + 1, seq, c->anim);
        }
    }
    else
        ob_move_add(buf, size, &used, "\nCommands: none\n");

#ifndef OB_MOVE_LIST_NO_CANCEL
    if (model->animation && used < size - 40)
    {
        int lineused = 0;
        char line[512];
        line[0] = 0;
        for (i = 0; i < MAX_ANIS && lineused < (int)sizeof(line) - 20; i++)
        {
            s_anim *an = model->animation[i];
            if (an && an->cancel)
            {
                const char *aname = ob_move_anim_name(i);
                lineused += snprintf(line + lineused, sizeof(line) - (size_t)lineused,
                                     "%s%s", lineused ? ", " : "",
                                     aname ? aname : "anim");
            }
        }
        if (line[0])
            ob_move_add(buf, size, &used, "\nCancelable: %s\n", line);
    }
#endif

    return used;
}

#endif
