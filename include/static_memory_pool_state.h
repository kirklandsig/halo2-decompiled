/* The game sets aside one block at startup, mainly for sound buffers and record pools.
   Allocations last until shutdown. */

#ifndef STATIC_MEMORY_POOL_STATE_H
#define STATIC_MEMORY_POOL_STATE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* program_initialize supplies the block. Each allocation advances size by the bytes used, including padding. */
struct s_static_memory_pool
{
	/* Set when a new map begins. Nothing reads it. static_memory_pool_mark_initialized writes only the first byte. */
	union
	{
		dword initialized;
		struct
		{
			bool initialized_byte;
			byte unknown_1[3];
		} bytes;
	} flags;
	/* Address of the block reserved at startup. */
	dword base;
	/* The next allocation starts at base + size before alignment. */
	long size;
	/* The checksum covers the sequence of allocation sizes, each including its alignment padding.
	   Each allocation adds to it, but nothing compares it. */
	dword checksum;
};

CHECK_OFFSET(s_static_memory_pool, flags, 0);
CHECK_OFFSET(s_static_memory_pool, base, 4);
CHECK_OFFSET(s_static_memory_pool, size, 8);
CHECK_OFFSET(s_static_memory_pool, checksum, 12);
CHECK_SIZE(s_static_memory_pool, 0x10);

extern s_static_memory_pool g_static_memory_pool;

#endif
