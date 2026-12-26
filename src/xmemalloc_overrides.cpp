// @flags /O2 /Gr
/* The game routes voice allocations to voice pools and type 1 sound driver requests to a static
   block. This file also checks for demo disc launches. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "xmemalloc_overrides.h"
#include "main_requests.h"

/* Allocator IDs intercepted by XMemAlloc and XMemFree. */
enum
{
	_xmem_allocator_sound_driver = 0x82,
	_xmem_allocator_voice_89 = 0x89,
	_xmem_allocator_voice_8a = 0x8a
};

// A launch from the demo menu appends "xdemo " with a trailing space. main_play_intro_movie
// compares against "xdemo" without the space. This check always returns true.
// @retail 0x12200
bool launch_data_check_demo(void)
{
	DWORD launch_type;
	LAUNCH_DATA launch_payload_blob;

	if (XGetLaunchInfo(&launch_type, &launch_payload_blob) == ERROR_SUCCESS && launch_type == LDT_TITLE &&
		strcmp((char const *)&launch_payload_blob, "XDEMOS") == 0)
	{
		char const *cursor = g_launch_argument_string;
		unsigned long length = 0;

		while (length < sizeof(g_launch_argument_string) && *cursor++)
		{
			++length;
		}
		strncpy(g_launch_argument_string + length, "xdemo ", sizeof(g_launch_argument_string) - length);
		g_launch_argument_string[sizeof(g_launch_argument_string) - 1] = 0;
	}
	return true;
}

void *voice_allocate(long size, long attributes);
void voice_free(void *pointer, long attributes);

LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T size, DWORD attributes);

/* The sound driver allocator reuses this block for type 1 objects. */
void *g_sound_driver_static_block;
bool g_sound_driver_static_block_used;

#if !GAME_BUILD // The PC version links these in place of the library's.
__forceinline LPVOID __stdcall XMemAlloc(SIZE_T dwSize, DWORD dwAllocAttributes);
#endif

// Allocates memory according to the allocator ID and object type. Both voice IDs use the currently selected
// voice pool and ignore the other attributes. Every type 1 sound driver request gets the same static block.
// Other requests use the default allocator.
// @retail 0x12280
LPVOID __stdcall XMemAlloc(SIZE_T dwSize, DWORD dwAllocAttributes)
{
	switch (((XALLOC_ATTRIBUTES *)&dwAllocAttributes)->dwAllocatorId)
	{
	case _xmem_allocator_sound_driver:
		return sound_driver_static_block_allocate(dwSize, dwAllocAttributes);
	case _xmem_allocator_voice_89:
	case _xmem_allocator_voice_8a:
		return voice_allocate(dwSize, dwAllocAttributes);
	default:
		return XMemAllocDefault(dwSize, dwAllocAttributes);
	}
}

#if !GAME_BUILD // The PC version links these in place of the library's.
__forceinline void __stdcall XMemFree(PVOID pAddress, DWORD dwAllocAttributes);
#endif

// Releases memory according to the allocator ID. Voice allocations return to the currently selected pool.
// Freeing the sound driver's static block only marks it available. All other allocations use the default release.
// @retail 0x122c0
void __stdcall XMemFree(PVOID pAddress, DWORD dwAllocAttributes)
{
	switch (((XALLOC_ATTRIBUTES *)&dwAllocAttributes)->dwAllocatorId)
	{
	case _xmem_allocator_sound_driver:
		if (g_sound_driver_static_block == pAddress)
		{
			g_sound_driver_static_block_used = false;
			return;
		}
		XMemFreeDefault(pAddress, dwAllocAttributes);
		return;
	case _xmem_allocator_voice_89:
	case _xmem_allocator_voice_8a:
		voice_free(pAddress, dwAllocAttributes);
		return;
	}
	XMemFreeDefault(pAddress, dwAllocAttributes);
}
