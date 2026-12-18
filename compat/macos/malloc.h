/*
 * macOS compatibility shim for <malloc.h>.
 *
 * macOS has no <malloc.h>; the OpenBOR engine sources include it for
 * malloc/free and, on some builds, struct mallinfo for memory logging.
 * Map the header to <stdlib.h> and provide zeroed mallinfo() so those
 * diagnostic-only call sites compile and link on macOS.
 */

#ifndef ROMSETBOR_MACOS_MALLOC_H
#define ROMSETBOR_MACOS_MALLOC_H

#include <stdlib.h>

struct mallinfo
{
    int arena;
    int ordblks;
    int smblks;
    int hblks;
    int hblkhd;
    int usmblks;
    int fsmblks;
    int uordblks;
    int fordblks;
    int keepcost;
};

static struct mallinfo mallinfo(void)
{
    struct mallinfo mi;
    mi.arena = 0;
    mi.ordblks = 0;
    mi.smblks = 0;
    mi.hblks = 0;
    mi.hblkhd = 0;
    mi.usmblks = 0;
    mi.fsmblks = 0;
    mi.uordblks = 0;
    mi.fordblks = 0;
    mi.keepcost = 0;
    return mi;
}

#endif
