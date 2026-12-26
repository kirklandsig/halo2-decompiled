// @flags /O2 /Ob1 /Gr
/* The sound driver reserves one block from the static memory pool at startup.
   Every type 1 request to allocator 0x82 in xmemalloc_overrides.cpp gets this same block. */

#include "pool_storage.h"
#include "base_definitions.h"
#include "crc.h"
#include <xtl.h>
#include <string.h>
#include "sound_driver_static_block.h"
#include "xmemalloc_overrides.h"

enum
{
	k_sound_driver_static_block_size = 0xcc
};

// Takes the block, aligned to 16 bytes, from the static memory pool and marks it free.
// @retail 0x12c040
void sound_driver_static_block_initialize(void)
{
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + 15) & ~15);
	long aligned_size = (memory - top) + k_sound_driver_static_block_size;

	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
	g_sound_driver_static_block = memory;
	g_sound_driver_static_block_used = false;
}

// Hands out the static block for objects of type 1 and default memory for all others. It tests neither the
// size asked for nor whether the block is already in use.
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
			memset(block, 0, k_sound_driver_static_block_size);
		}
		return block;
	}
	return XMemAllocDefault(dwSize, dwAllocAttributes);
}
