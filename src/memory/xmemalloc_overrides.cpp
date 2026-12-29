// @flags /O2 /Gr
/* Overrides XMemAlloc and XMemFree to route voice allocations to voice pools and sound driver requests
   with dwObjectType 1 to a static block. sound_driver_static_block.cpp reserves and hands out that block. */

#include "base_definitions.h"
#include <xtl.h>
#include "xmemalloc_overrides.h"
#include "port_differences.h"

/* Allocator IDs intercepted by XMemAlloc and XMemFree. The game routes both voice IDs to the same voice
   pool and does not distinguish them, so they go by their numbers. */
enum
{
	_xmem_allocator_sound_driver = 0x82,
	_xmem_allocator_voice_89 = 0x89,
	_xmem_allocator_voice_8a = 0x8a
};

void *voice_allocate(long size, long attributes);
void voice_free(void *pointer, long attributes);

LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T size, DWORD attributes);

/* The sound driver allocator reuses this block for type 1 objects. */
void *g_sound_driver_static_block;
bool g_sound_driver_static_block_used;

// The matching build first declares XMemAlloc and XMemFree __forceinline. The PC version leaves these
// declarations out and links the two functions below in place of the library's.
CONSOLE_ONLY(__forceinline LPVOID __stdcall XMemAlloc(SIZE_T dwSize, DWORD dwAllocAttributes);)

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

CONSOLE_ONLY(__forceinline void __stdcall XMemFree(PVOID pAddress, DWORD dwAllocAttributes);)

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
