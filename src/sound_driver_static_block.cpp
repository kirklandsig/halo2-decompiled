// @flags /O2 /Ob1 /Gr
#include "pool_storage.h"
/* SOUND_DRIVER_STATIC_BLOCK.CPP: the block the 0x82 allocator (XMemAlloc,
   xmemalloc_overrides.cpp) hands out: 0xcc bytes taken from the static memory pool
   at startup, handed out whole to the one object of type 1 that asks */

#include "base_definitions.h"
#include "crc.h"
#include <xtl.h>
#include <string.h>

/* the static memory pool (defined with the sound code, sound_driver_voices_and_fades.cpp) */

/* xmemalloc_overrides.cpp */
extern void *g_sound_driver_static_block;
extern bool g_sound_driver_static_block_used;

// Takes a small aligned block from the static memory pool and marks it free.
// @retail 0x12c040
void sound_driver_static_block_initialize(void)
{
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + 15) & ~15);
	long aligned_size = (memory - top) + 0xcc;

	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
	g_sound_driver_static_block = memory;
	g_sound_driver_static_block_used = false;
}

// Hands out the static block for the first object type and uses the default allocator for all others.
// @retail 0x12c090
LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T dwSize, DWORD dwAllocAttributes)
{
	XALLOC_ATTRIBUTES *attributes = (XALLOC_ATTRIBUTES *)&dwAllocAttributes;

	if (attributes->dwObjectType == 1)
	{
		void *block = g_sound_driver_static_block;

		g_sound_driver_static_block_used = true;
		if (attributes->dwZeroInitialize)
		{
			memset(block, 0, 0xcc);
		}
		return block;
	}
	return XMemAllocDefault(dwSize, dwAllocAttributes);
}
