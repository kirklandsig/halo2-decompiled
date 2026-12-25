// @flags /O2 /Gr
/* The game routes voice allocations to voice pools and type 1 sound driver requests to a static
   block. This file also checks for demo disc launches. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "xmemalloc_overrides.h"
#include "main_requests.h"

// Appends the word xdemo to the launch string when the demo disc's menu started the game. The result is
// always true.
// @retail 0x12200
bool launch_data_check_demo(void)
{
    DWORD type;
    LAUNCH_DATA launch_payload_blob;
    if (XGetLaunchInfo(&type, &launch_payload_blob) == ERROR_SUCCESS && type == LDT_TITLE &&
        strcmp((char const *)&launch_payload_blob, "XDEMOS") == 0)
    {
        char const *cursor = g_launch_argument_string;
        unsigned long length = 0;
        while (length < 8 && *cursor++)
            ++length;
        strncpy(g_launch_argument_string + length, "xdemo ", 8 - length);
        g_launch_argument_string[7] = 0;
    }
    return true;
}

void *voice_allocate(long size, long attributes);
void voice_free(void *pointer, long attributes);

LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T size, DWORD attributes);

/* Allocator 0x82 reuses this block for type 1 objects. */
void *g_sound_driver_static_block;
bool g_sound_driver_static_block_used;

#if !GAME_BUILD // The PC version links these in place of the library's.
__forceinline LPVOID __stdcall XMemAlloc(SIZE_T dwSize, DWORD dwAllocAttributes);
#endif

// Allocators 0x89 and 0x8a use the voice pools. Only type 1 objects from allocator 0x82 use the static
// block. All other requests use the default allocator.
// @retail 0x12280
LPVOID __stdcall XMemAlloc(SIZE_T dwSize, DWORD dwAllocAttributes)
{
	switch (((XALLOC_ATTRIBUTES *)&dwAllocAttributes)->dwAllocatorId)
	{
	case 0x82:
		return sound_driver_static_block_allocate(dwSize, dwAllocAttributes);
	case 0x89:
	case 0x8a:
		return voice_allocate(dwSize, dwAllocAttributes);
	default:
		return XMemAllocDefault(dwSize, dwAllocAttributes);
	}
}

#if !GAME_BUILD // The PC version links these in place of the library's.
__forceinline void __stdcall XMemFree(PVOID pAddress, DWORD dwAllocAttributes);
#endif

// Freeing the static block only marks it available. Other objects from 0x82 use the default release.
// @retail 0x122c0
void __stdcall XMemFree(PVOID pAddress, DWORD dwAllocAttributes)
{
	switch (((XALLOC_ATTRIBUTES *)&dwAllocAttributes)->dwAllocatorId)
	{
	case 0x82:
		if (g_sound_driver_static_block == pAddress)
		{
			g_sound_driver_static_block_used = false;
			return;
		}
		XMemFreeDefault(pAddress, dwAllocAttributes);
		return;
	case 0x89:
	case 0x8a:
		voice_free(pAddress, dwAllocAttributes);
		return;
	}
	XMemFreeDefault(pAddress, dwAllocAttributes);
}
