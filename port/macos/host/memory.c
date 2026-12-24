/* port/macos/host/memory.c: the console's memory calls on the window, in port/runtime/memory.c's place (which is tied to
   Linux). The rules are that file's: VirtualAlloc's memory lies below 0x80000000, XPhysicalAlloc's block for physical
   address a lies at 0x80000000 | a. */
#include <stdint.h>
#include <stdio.h>

#include "../pass/guest_bias.h"
#include "window.h"

typedef uint32_t DWORD;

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
void *host_XPhysicalAlloc(DWORD size, DWORD lowest, DWORD alignment, DWORD protection)
{
    (void)alignment, (void)protection;
    void *block = window_pages(size, 0x80000000u | lowest);
    printf("XPhysicalAlloc(%#x at %#x) -> %p\n", size, lowest, block);
    return block;
}
void host_MmFreeContiguousMemory(void *address) { window_release(address); }
void host_XPhysicalProtect(void *address, DWORD size, DWORD protection) { (void)address, (void)size, (void)protection; }
/* the game reads the free physical memory alone (+0xc): what a console of 64 MB has to spare */
void host_GlobalMemoryStatus(DWORD *status)
{
    DWORD *to = (DWORD *)(GUEST_BIAS | (uint32_t)(uintptr_t)status);
    for (int i = 0; i < 8; ++i)
        to[i] = 0;
    to[0] = 32;
    to[2] = 0x4000000;
    to[3] = 0x2000000;
}
void *host_XMemAllocDefault(DWORD size, DWORD attributes) { return window_alloc(size, attributes >> 30 & 1); }
void host_XMemFreeDefault(void *block, DWORD attributes) { (void)attributes, window_free(block); }
