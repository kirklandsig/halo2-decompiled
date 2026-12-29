// @flags /O2 /Ob1 /Gr
/* The sound driver reserves one block from the static memory pool at startup.
   Every type 1 request to allocator 0x82 in xmemalloc_overrides.cpp gets this same block. */

#include "static_memory_pool_state.h"
#include "base_definitions.h"
#include "crc.h"
#include <xtl.h>
#include <string.h>
#include "sound_driver_static_block.h"
#include "xmemalloc_overrides.h"

enum
{
	k_sound_driver_static_block_size = 0xcc,
	k_static_block_alignment_mask = 15,
	k_static_block_object_type = 1
};

// Reserves the sound driver's block in the static memory pool and marks it free.
// The size added to the pool checksum includes the alignment padding.
// @retail 0x12c040
void sound_driver_static_block_initialize(void)
{
	byte *top = (byte *)(g_static_memory_pool.size + g_static_memory_pool.base);
	byte *memory = (byte *)(((dword)top + k_static_block_alignment_mask) & ~k_static_block_alignment_mask);
	long aligned_size = (memory - top) + k_sound_driver_static_block_size;

	g_static_memory_pool.size += aligned_size;
	crc32_add_bytes(&g_static_memory_pool.checksum, &aligned_size, sizeof(aligned_size));
	g_sound_driver_static_block = memory;
	g_sound_driver_static_block_used = false;
}

// Hands out the static block for objects of type 1 and default memory for all others. It tests neither the
// size asked for nor whether the block is already in use.
// @retail 0x12c090
LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T dwSize, DWORD dwAllocAttributes)
{
	XALLOC_ATTRIBUTES *attributes = (XALLOC_ATTRIBUTES *)&dwAllocAttributes;

	if (attributes->dwObjectType == k_static_block_object_type)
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
