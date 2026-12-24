// @flags /O2 /Gr
/* XMEMALLOC_OVERRIDES.CPP: the title's XMemAlloc and XMemFree, which send the
   voice allocators' requests to the voice pools (decompiled by lane D for
   the voice chat, outside its region) */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>

extern char g_launch_argument_string[8];

// Appends the word xdemo to the launch string when the launch data carries the demo mark.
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

/* src/network_voice.cpp */
void *voice_allocate(long size, long attributes);
void voice_free(void *pointer, long attributes);

/* not decompiled yet */
LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T size, DWORD attributes);

/* the last block of the 0x82 allocator */
void *g_sound_driver_static_block;
bool g_sound_driver_static_block_used;

#if !GAME_BUILD // the game build links these overrides in place of the library's
__forceinline LPVOID __stdcall XMemAlloc(SIZE_T dwSize, DWORD dwAllocAttributes);
#endif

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

#if !GAME_BUILD // the game build links these overrides in place of the library's
__forceinline void __stdcall XMemFree(PVOID pAddress, DWORD dwAllocAttributes);
#endif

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
