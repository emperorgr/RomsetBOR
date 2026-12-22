/*
 * RomsetBOR - the on-screen "save states question" (docs/save-question.md).
 * Drawn before the game loads; answered with the keyboard or any pad.
 */
#ifndef OB_SAVE_PROMPT_H
#define OB_SAVE_PROMPT_H

#include <SDL.h>

#include "fb_host.h"

enum
{
    SAVE_PROMPT_QUIT = -2,      /* the window was closed */
    SAVE_PROMPT_CANCEL = -1,    /* "not now" */
    SAVE_PROMPT_NO = 0,
    SAVE_PROMPT_YES = 1
};

/* 0 when nobody can see or answer a question in this window. */
int save_prompt_possible(SDL_Window *window);

/* Blocks until the user answers. use_gl selects the OpenGL presenter,
 * otherwise `renderer` is used. */
int save_prompt_run(SDL_Window *window, SDL_Renderer *renderer, int use_gl,
                    const fb_save_question *question);

#endif
