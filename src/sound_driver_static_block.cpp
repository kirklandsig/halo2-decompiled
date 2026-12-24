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
extern void *g_510c3c;
extern bool g_510c40;

// Takes a small aligned block from the static memory pool and marks it free.
// @retail 0x12c040
void sound_driver_static_block_initialize(void)
{
	byte *top = (byte *)(g_pool_storage.size + g_pool_storage.base);
	byte *memory = (byte *)(((dword)top + 15) & ~15);
	long aligned_size = (memory - top) + 0xcc;

	g_pool_storage.size += aligned_size;
	crc32_add_bytes(&g_pool_storage.checksum, &aligned_size, sizeof(aligned_size));
	g_510c3c = memory;
	g_510c40 = false;
}

// Hands out the static block for the first object type and uses the default allocator for all others.
// @retail 0x12c090
LPVOID WINAPI sound_driver_static_block_allocate(SIZE_T dwSize, DWORD dwAllocAttributes)
{
	XALLOC_ATTRIBUTES *attributes = (XALLOC_ATTRIBUTES *)&dwAllocAttributes;

	if (attributes->dwObjectType == 1)
	{
		void *block = g_510c3c;

		g_510c40 = true;
		if (attributes->dwZeroInitialize)
		{
			memset(block, 0, 0xcc);
		}
		return block;
	}
	return XMemAllocDefault(dwSize, dwAllocAttributes);
}
