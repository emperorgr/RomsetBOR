/*
 * Test only (Linux): LD_PRELOAD library that plugs virtual SDL pads into the
 * running romsetbor and presses their buttons as a test script asks. The
 * program itself is unchanged; it sees ordinary hot-plugged devices.
 *
 * Commands are appended to the file named by $SQPAD_FILE, one per line:
 *   attach <slot> gc|joy [name]     game controller, or a joystick SDL does not know
 *   btn <slot> <button> 0|1
 *   axis <slot> <axis> <value>
 *   hat <slot> <hat> <mask>
 *   detach <slot>
 * gcc -shared -fPIC sqpad_shim.c -o sqpad.so $(sdl2-config --cflags) -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

static SDL_Joystick *pads[8];

static int device_index(SDL_JoystickID id)
{
    int i;
    for (i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_JoystickGetDeviceInstanceID(i) == id)
            return i;
    return -1;
}

static void command(const char *line)
{
    char op[16], kind[16] = "", name[64] = "";
    int slot = 0, a = 0, b = 0;

    if (sscanf(line, "%15s %d", op, &slot) < 2 || slot < 0 || slot >= 8)
        return;
    if (!strcmp(op, "attach"))
    {
        SDL_VirtualJoystickDesc d;
        int gc, index;
        sscanf(line, "%*s %*d %15s %63[^\n]", kind, name);
        gc = !strcmp(kind, "gc");
        memset(&d, 0, sizeof(d));
        d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        d.type = gc ? SDL_JOYSTICK_TYPE_GAMECONTROLLER : SDL_JOYSTICK_TYPE_UNKNOWN;
        d.naxes = gc ? SDL_CONTROLLER_AXIS_MAX : 6;
        d.nbuttons = gc ? SDL_CONTROLLER_BUTTON_MAX : 24;
        d.nhats = gc ? 0 : 1;
        d.name = name[0] ? name : (gc ? "Virtual Pad" : "Virtual Stick");
        /* a product id per name gives each kind of pad its own GUID */
        d.vendor_id = 0x1209;
        d.product_id = (Uint16)(SDL_strlen(d.name) * 257 + (gc ? 1 : 2));
        index = SDL_JoystickAttachVirtualEx(&d);
        if (index >= 0)
            pads[slot] = SDL_JoystickOpen(index);
        if (gc && pads[slot])
        {   /* triggers at rest: SDL maps the whole axis range to 0..32767 */
            SDL_JoystickSetVirtualAxis(pads[slot], SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
            SDL_JoystickSetVirtualAxis(pads[slot], SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        }
        fprintf(stderr, "sqpad: attach %d %s -> %d %s\n", slot, kind, index,
                index < 0 ? SDL_GetError() : "");
    }
    else if (pads[slot] && !strcmp(op, "detach"))
    {
        int index = device_index(SDL_JoystickInstanceID(pads[slot]));
        SDL_JoystickClose(pads[slot]);
        pads[slot] = NULL;
        if (index >= 0)
            SDL_JoystickDetachVirtual(index);
    }
    else if (pads[slot] && sscanf(line, "%*s %*d %d %d", &a, &b) == 2)
    {
        if (!strcmp(op, "btn"))
            SDL_JoystickSetVirtualButton(pads[slot], a, (Uint8)b);
        else if (!strcmp(op, "axis"))
            SDL_JoystickSetVirtualAxis(pads[slot], a, (Sint16)b);
        else if (!strcmp(op, "hat"))
            SDL_JoystickSetVirtualHat(pads[slot], a, (Uint8)b);
    }
}

static void pump(void)
{
    static long done;
    static int busy;
    const char *path = getenv("SQPAD_FILE");
    char line[200];
    FILE *f;

    if (!path || busy || !(f = fopen(path, "r")))
        return;
    busy = 1;
    fseek(f, done, SEEK_SET);
    while (fgets(line, sizeof(line), f) && strchr(line, '\n'))
    {
        done = ftell(f);
        command(line);
    }
    fclose(f);
    busy = 0;
}

int SDL_PollEvent(SDL_Event *event)
{
    static int (*real)(SDL_Event *);
    if (!real)
        real = (int (*)(SDL_Event *))dlsym(RTLD_NEXT, "SDL_PollEvent");
    pump();
    return real(event);
}
