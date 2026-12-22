/*
 * RomsetBOR - module address, build identity and kind (see fb_module_id.h).
 * A host file: <windows.h> cannot be included in the engines' sources.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include <stddef.h>
#include <string.h>

#include "fb_module_id.h"

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <link.h>
#endif

static uint64_t fb_mix(uint64_t h, const unsigned char *p, size_t n)
{
    size_t i;
    /* FNV-1a over 8-byte words: fast enough for a 50 MB core */
    for (i = 0; i + 8 <= n; i += 8)
    {
        uint64_t w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 1099511628211ULL;
        h ^= h >> 29;
    }
    for (; i < n; i++)
        h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}

#if defined(_WIN32)

static HMODULE fb_self(void)
{
    HMODULE m = NULL;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)(const void *)&fb_module_base, &m))
        return NULL;
    return m;
}

uint64_t fb_module_base(void)
{
    return (uint64_t)(uintptr_t)fb_self();
}

int fb_module_is_library(void)
{
    HMODULE m = fb_self();
    return m && m != GetModuleHandleA(NULL);
}

uint64_t fb_module_build_id(void)
{
    static uint64_t id;
    const unsigned char *base = (const unsigned char *)fb_self();
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    const IMAGE_NT_HEADERS *nt;
    const IMAGE_SECTION_HEADER *s;
    uint64_t h = 1469598103934665603ULL;
    unsigned i;
    if (id || !base)
        return id;
    nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    s = IMAGE_FIRST_SECTION(nt);
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
    {
        uint32_t where[2];
        where[0] = s->VirtualAddress;
        where[1] = s->Misc.VirtualSize;
        h = fb_mix(h, (const unsigned char *)where, sizeof(where));
        /* code only: the loader writes into some read-only data */
        if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE)
            if (!(s->Characteristics & IMAGE_SCN_MEM_WRITE))
                h = fb_mix(h, base + s->VirtualAddress, s->Misc.VirtualSize);
    }
    id = h ? h : 1;
    return id;
}

#elif defined(__linux__)

struct fb_find
{
    uintptr_t addr;
    uint64_t base, hash;
    int found, is_main, index;
};

static int fb_find_cb(struct dl_phdr_info *info, size_t size, void *arg)
{
    struct fb_find *f = (struct fb_find *)arg;
    int i, mine = 0, index = f->index++;
    (void)size;
    for (i = 0; i < info->dlpi_phnum; i++)
    {
        const ElfW(Phdr) *p = &info->dlpi_phdr[i];
        if (p->p_type == PT_LOAD && f->addr >= info->dlpi_addr + p->p_vaddr &&
            f->addr < info->dlpi_addr + p->p_vaddr + p->p_memsz)
            mine = 1;
    }
    if (!mine)
        return 0;
    f->found = 1;
    f->is_main = index == 0; /* the program itself is always listed first */
    f->hash = 1469598103934665603ULL;
    for (i = 0; i < info->dlpi_phnum; i++)
    {
        const ElfW(Phdr) *p = &info->dlpi_phdr[i];
        uint64_t where[3];
        if (p->p_type != PT_LOAD)
            continue;
        if (!f->base)
            f->base = info->dlpi_addr + p->p_vaddr;
        where[0] = p->p_vaddr;
        where[1] = p->p_memsz;
        where[2] = p->p_flags;
        f->hash = fb_mix(f->hash, (const unsigned char *)where, sizeof(where));
        if (!(p->p_flags & PF_W) && (p->p_flags & PF_R))
            f->hash = fb_mix(f->hash, (const unsigned char *)(info->dlpi_addr + p->p_vaddr),
                             p->p_filesz);
    }
    return 1;
}

static const struct fb_find *fb_self(void)
{
    static struct fb_find f;
    if (!f.found)
    {
        memset(&f, 0, sizeof(f));
        f.addr = (uintptr_t)&fb_module_base;
        dl_iterate_phdr(fb_find_cb, &f);
    }
    return &f;
}

uint64_t fb_module_base(void) { return fb_self()->base; }
uint64_t fb_module_build_id(void) { return fb_self()->found ? fb_self()->hash : 0; }
int fb_module_is_library(void) { return fb_self()->found && !fb_self()->is_main; }

#else

uint64_t fb_module_base(void) { return 0; }
uint64_t fb_module_build_id(void) { return 0; }
int fb_module_is_library(void) { return 0; }

#endif
