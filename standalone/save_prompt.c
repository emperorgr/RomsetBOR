/*
 * RomsetBOR - the on-screen "save states question" (see save_prompt.h).
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <SDL_syswm.h>
#endif

#include "save_prompt.h"
#include "input.h"
#include "overlay.h"
#include "menu_theme.h"
#include "gl_video.h"
#include "pak_tag.h"
#include "fb_trace.h"

#define PW 320
#define PH 240
#define COLS 50             /* characters that fit between the margins */
#define GRACE_MS 400        /* input still arriving from the launch is ignored */
#define RELEASE_WAIT_MS 1500
#define AXIS_ON 20000
#define AXIS_OFF 10000

int save_prompt_possible(SDL_Window *window)
{
    const char *driver = SDL_GetCurrentVideoDriver();

    if (!window || !driver || !strcmp(driver, "dummy") || !strcmp(driver, "offscreen"))
        return 0;
    if (SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))
        return 0;
#ifdef _WIN32
    {
        STARTUPINFOW si;
        SDL_SysWMinfo wm;

        /* a caller that asked for a hidden or minimised window */
        memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        GetStartupInfoW(&si);
        if ((si.dwFlags & STARTF_USESHOWWINDOW) &&
            (si.wShowWindow == SW_HIDE || si.wShowWindow == SW_MINIMIZE ||
             si.wShowWindow == SW_SHOWMINIMIZED || si.wShowWindow == SW_SHOWMINNOACTIVE ||
             si.wShowWindow == SW_FORCEMINIMIZE))
            return 0;
        SDL_VERSION(&wm.version);
        if (SDL_GetWindowWMInfo(window, &wm) && wm.subsystem == SDL_SYSWM_WINDOWS &&
            (!IsWindowVisible(wm.info.win.window) || IsIconic(wm.info.win.window)))
            return 0;
    }
#endif
    return 1;
}

/* ---------------------------------------------------------------- drawing */

/* The overlay font is ASCII only. A name that is mostly something else is left
 * out rather than shown as question marks. */
static void printable_name(const char *path, char *out, size_t size)
{
    const unsigned char *p = (const unsigned char *)ob_pak_basename(path);
    const unsigned char *dot = (const unsigned char *)strrchr((const char *)p, '.');
    size_t n = 0, odd = 0;

    for (; *p && p != dot && n + 1 < size && n < COLS - 2; p++)
    {
        if (*p >= 32 && *p < 127)
            out[n++] = (char)*p;
        else if ((*p & 0xC0) != 0x80)   /* one '?' per UTF-8 sequence */
        {
            out[n++] = '?';
            odd++;
        }
    }
    if (*p && p != dot && n > 3)
        memcpy(out + n - 3, "...", 3);
    out[n] = 0;
    if (odd * 3 > n)
        out[0] = 0;
}

static void line(ob_overlay *ov, int y, const char *text, uint32_t color)
{
    ob_overlay_text(ov, (PW - ob_overlay_text_width(text, 1)) / 2, y, text, color, 1);
}

static void draw(ob_overlay *ov, const fb_save_question *q, const char *name, int selected)
{
    char buf[128];
    int i;
    const menu_theme_t *t = menu_theme_current();

    ob_overlay_clear(ov);
    ob_overlay_rect(ov, 0, 0, PW, PH, t->panel);
    ob_overlay_text(ov, (PW - ob_overlay_text_width("SAVE STATES", 2)) / 2, 18,
                    "SAVE STATES", t->accent, 2);
    line(ov, 46, "Do you want save states for this game?", t->text);
    if (name[0])
        line(ov, 58, name, t->info);

    for (i = 0; i < 2; i++)     /* 0 = Yes, 1 = No */
    {
        int y = 76 + i * 20;
        int on = i == selected;
        if (i == 0)
            snprintf(buf, sizeof(buf), "%s Yes: engine %s, with save states",
                     on ? ">" : " ", q->alternative);
        else
            snprintf(buf, sizeof(buf), "%s No:  engine %s, best match",
                     on ? ">" : " ", q->engine);
        ob_overlay_rect(ov, 10, y - 5, PW - 20, 17, on ? t->accent : t->bar);
        ob_overlay_text(ov, 16, y, buf, on ? t->selected_text : t->text, 1);
    }

    line(ov, 122, "Saves are per engine; switching can hide old ones.", t->warning);
    buf[0] = 0;
    if (q->saves_engine && q->saves_alternative)
        snprintf(buf, sizeof(buf), "Each of these two engines has its own saves.");
    else if (q->saves_engine)
        snprintf(buf, sizeof(buf), "Your saves are on %s: No keeps them.", q->engine);
    else if (q->saves_alternative)
        snprintf(buf, sizeof(buf), "Your saves are on %s: Yes keeps them.", q->alternative);
    else if (q->saves_other)
        snprintf(buf, sizeof(buf), "Your saves are on %d: neither choice shows them.",
                 q->saves_other);
    if (buf[0])
        line(ov, 136, buf, t->warning);

    line(ov, 170, "Your answer is remembered for this game.", t->text);
    line(ov, 198, "Up/Down: choose   Enter or A: OK", t->success);
    line(ov, 210, "Esc or B: not now (asks again next time)", t->success);
}

/* ------------------------------------------------------------------ input */

enum { ACT_NONE, ACT_YES_ROW, ACT_NO_ROW, ACT_TOGGLE, ACT_OK, ACT_CANCEL,
       ACT_YES, ACT_NO, ACT_QUIT };

static int axis_action(int axis_is_y, int value, int *armed)
{
    if (value > -AXIS_OFF && value < AXIS_OFF)
    {
        *armed = 1;
        return ACT_NONE;
    }
    if (!*armed || (value > -AXIS_ON && value < AXIS_ON))
        return ACT_NONE;
    *armed = 0;
    (void)axis_is_y;
    return value < 0 ? ACT_YES_ROW : ACT_NO_ROW;
}

static int event_action(const SDL_Event *e, int armed[2])
{
    switch (e->type)
    {
    case SDL_QUIT:
        return ACT_QUIT;
    case SDL_KEYDOWN:
        if (e->key.repeat || (e->key.keysym.mod & KMOD_ALT))
            return ACT_NONE;
        switch (e->key.keysym.sym)
        {
        case SDLK_UP: case SDLK_LEFT: return ACT_YES_ROW;
        case SDLK_DOWN: case SDLK_RIGHT: return ACT_NO_ROW;
        case SDLK_TAB: return ACT_TOGGLE;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return ACT_OK;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: return ACT_CANCEL;
        case SDLK_y: return ACT_YES;
        case SDLK_n: return ACT_NO;
        default: return ACT_NONE;
        }
    case SDL_CONTROLLERBUTTONDOWN:
        switch (e->cbutton.button)
        {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return ACT_YES_ROW;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return ACT_NO_ROW;
        case SDL_CONTROLLER_BUTTON_A:
        case SDL_CONTROLLER_BUTTON_START: return ACT_OK;
        case SDL_CONTROLLER_BUTTON_B:
        case SDL_CONTROLLER_BUTTON_BACK: return ACT_CANCEL;
        default: return ACT_NONE;
        }
    case SDL_CONTROLLERAXISMOTION:
        if (e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX)
            return axis_action(0, e->caxis.value, &armed[0]);
        if (e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)
            return axis_action(1, e->caxis.value, &armed[1]);
        return ACT_NONE;
    /* joysticks SDL does not know as game controllers */
    case SDL_JOYBUTTONDOWN:
        if (SDL_GameControllerFromInstanceID(e->jbutton.which))
            return ACT_NONE;
        return e->jbutton.button == 0 ? ACT_OK : (e->jbutton.button == 1 ? ACT_CANCEL : ACT_NONE);
    case SDL_JOYHATMOTION:
        if (SDL_GameControllerFromInstanceID(e->jhat.which))
            return ACT_NONE;
        if (e->jhat.value & (SDL_HAT_UP | SDL_HAT_LEFT))
            return ACT_YES_ROW;
        return (e->jhat.value & (SDL_HAT_DOWN | SDL_HAT_RIGHT)) ? ACT_NO_ROW : ACT_NONE;
    case SDL_JOYAXISMOTION:
        if (e->jaxis.axis > 1 || SDL_GameControllerFromInstanceID(e->jaxis.which))
            return ACT_NONE;
        return axis_action(e->jaxis.axis, e->jaxis.value, &armed[e->jaxis.axis]);
    default:
        return ACT_NONE;
    }
}

/* Anything that could have answered the question still held down? */
static int answer_held(void)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int i;

    if (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER] || k[SDL_SCANCODE_SPACE] ||
        k[SDL_SCANCODE_ESCAPE] || k[SDL_SCANCODE_BACKSPACE])
        return 1;
    for (i = 0; i < SDL_NumJoysticks(); i++)
    {
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        SDL_GameController *gc = SDL_GameControllerFromInstanceID(id);
        SDL_Joystick *joy = SDL_JoystickFromInstanceID(id);
        if (gc)
        {
            if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A) ||
                SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B) ||
                SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START) ||
                SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK))
                return 1;
        }
        else if (joy && (SDL_JoystickGetButton(joy, 0) || SDL_JoystickGetButton(joy, 1)))
            return 1;
    }
    return 0;
}

int save_prompt_run(SDL_Window *window, SDL_Renderer *renderer, int use_gl,
                    const fb_save_question *q)
{
    ob_overlay ov;
    uint32_t *black = NULL;
    char name[COLS + 1];
    int selected, result = SAVE_PROMPT_CANCEL, done = 0;
    int armed[2] = { 1, 1 };
    Uint32 start;

    (void)window;
    memset(&ov, 0, sizeof(ov));
    if (!use_gl && !ob_overlay_init(&ov, renderer))
        return SAVE_PROMPT_CANCEL;
    if (!ob_overlay_resize(&ov, PW, PH))
        return SAVE_PROMPT_CANCEL;
    if (use_gl)
    {
        black = (uint32_t *)calloc(PW * PH, sizeof(uint32_t));
        if (!black)
        {
            ob_overlay_free(&ov);
            return SAVE_PROMPT_CANCEL;
        }
        gl_video_set_source_size(PW, PH);
    }
    else
        SDL_RenderSetLogicalSize(renderer, PW, PH);

    printable_name(q->content_path, name, sizeof(name));
    /* The default keeps the saves the game already has; without any it is the
     * engine that would have been used anyway. */
    selected = (q->saves_alternative && !q->saves_engine) ? 0 : 1;
    fb_trace("save question: shown (%s or %s), default %s", q->alternative, q->engine,
             selected ? "no" : "yes");
    fprintf(stderr, "[RomsetBOR] save states question: yes = %s, no = %s\n",
            q->alternative, q->engine);

    start = SDL_GetTicks();
    while (!done)
    {
        SDL_Event e;

        while (!done && SDL_PollEvent(&e))
        {
            int act;
            ob_input_handle_event(&e);
            act = event_action(&e, armed);
            if (act != ACT_QUIT && SDL_GetTicks() - start < GRACE_MS)
                continue;
            switch (act)
            {
            case ACT_YES_ROW: selected = 0; break;
            case ACT_NO_ROW: selected = 1; break;
            case ACT_TOGGLE: selected = !selected; break;
            case ACT_OK: result = selected ? SAVE_PROMPT_NO : SAVE_PROMPT_YES; done = 1; break;
            case ACT_YES: result = SAVE_PROMPT_YES; done = 1; break;
            case ACT_NO: result = SAVE_PROMPT_NO; done = 1; break;
            case ACT_CANCEL: result = SAVE_PROMPT_CANCEL; done = 1; break;
            case ACT_QUIT: result = SAVE_PROMPT_QUIT; done = 1; break;
            default: break;
            }
        }
        ob_input_poll();    /* opens pads that were just plugged in */

        draw(&ov, q, name, selected);
        if (use_gl)
        {
            gl_video_present(black, PW, PH);
            gl_video_present_overlay(ov.pixels, PW, PH);
            gl_video_end_frame();
        }
        else
        {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            ob_overlay_present(&ov);
        }
        SDL_Delay(16);
    }

    /* the game must not see the button that answered */
    start = SDL_GetTicks();
    while (result != SAVE_PROMPT_QUIT && answer_held() && SDL_GetTicks() - start < RELEASE_WAIT_MS)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            ob_input_handle_event(&e);
        SDL_Delay(10);
    }

    if (!use_gl)
    {
        SDL_RenderSetLogicalSize(renderer, 0, 0);
        SDL_RenderClear(renderer);
        SDL_RenderPresent(renderer);
    }
    ob_overlay_free(&ov);
    free(black);
    return result;
}
