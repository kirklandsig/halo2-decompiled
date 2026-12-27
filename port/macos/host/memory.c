/* port/macos/host/memory.c: the console's memory calls on the window (window.c), in the place of port/runtime/memory.c,
   which does not build here. The rules are that file's: VirtualAlloc's memory lies below 0x80000000, XPhysicalAlloc's
   block for the physical address a lies at 0x80000000 | a. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "../pass/guest_bias.h"
#include "window.h"

typedef uint32_t DWORD;
#define PHYSICAL 0x80000000u
#define CONSOLE_PAGE_MASK (4096u - 1) /* XPhysicalProtect reports 4 KB pages even on a Mac with 16 KB pages. */
#define ZEROED_BIT 30 /* of XMemAlloc's attributes */

/* ---- pages ---- */

void *host_VirtualAlloc(void *address, DWORD size, DWORD type, DWORD protection)
{
    (void)type, (void)protection;
    return address ? NULL : window_pages(size, 0);
}
int host_VirtualFree(void *address, DWORD size, DWORD type)
{
    (void)size, (void)type;
    return window_release(address);
}
void *host_XPhysicalAlloc(DWORD size, DWORD asked_address, DWORD alignment, DWORD protection)
{
    (void)alignment, (void)protection;
    void *block = window_pages(size, PHYSICAL | asked_address);
    printf("XPhysicalAlloc(%#x at %#x) -> %p\n", size, asked_address, block);
    return block;
}
void host_MmFreeContiguousMemory(void *address) { window_release(address); }

/* XPhysicalProtect tells the graphics backend when the game reuses physical memory.
   The backend keeps its own copies of textures. The game's texture cache makes this call when it replaces a picture.
   For a nonempty range, the registered callback receives all 4 KB console pages the range touches
   (port/runtime/host_memory.h). The Mac's page protection stays unchanged. */
typedef void (*handed_on)(void *address, size_t length, unsigned long protection);
static handed_on handed_on_call;
void port_host_physical_protect_call(handed_on call) { __atomic_store_n(&handed_on_call, call, __ATOMIC_RELEASE); }
void host_XPhysicalProtect(void *address, DWORD size, DWORD protection)
{
    handed_on call = __atomic_load_n(&handed_on_call, __ATOMIC_ACQUIRE);
    uint32_t at = (uint32_t)(uintptr_t)address;
    uint32_t start = at & ~CONSOLE_PAGE_MASK;
    uint32_t end = (at + size + CONSOLE_PAGE_MASK) & ~CONSOLE_PAGE_MASK;
    if (call && size)
        call((void *)(GUEST_BIAS | start), end - start, protection);
}

/* Reports the console's total and free physical memory. The game reads only how much is free. */
void host_GlobalMemoryStatus(DWORD *status)
{
    DWORD *to = (DWORD *)(GUEST_BIAS | (uint32_t)(uintptr_t)status);
    for (int i = 0; i < 8; ++i)
        to[i] = 0;
    to[0] = 32;        /* the record's own size */
    to[2] = 0x4000000; /* the physical memory */
    to[3] = 0x2000000; /* what is free of it */
}

/* ---- the default heap ---- */

void *host_XMemAllocDefault(DWORD size, DWORD attributes) { return window_alloc(size, attributes >> ZEROED_BIT & 1); }
void host_XMemFreeDefault(void *block, DWORD attributes) { (void)attributes, window_free(block); }
