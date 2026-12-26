/* The game sets aside one block at startup, mainly for sound buffers and record pools.
   Allocations last until shutdown. */

#ifndef POOL_STORAGE_H
#define POOL_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* program_initialize supplies the block. Each allocation advances size by the bytes used, including padding. */
struct s_pool_storage
{
	/* static_memory_pool_mark_initialized writes only the first byte. */
	union
	{
		dword initialized;
		struct
		{
			bool initialized_byte;
			byte unknown_1[3];
		} legacy;
	} flags;
	/* Address of the block reserved at startup. */
	dword base;
	/* The next allocation starts at base + size before alignment. */
	long size;
	/* The checksum covers the sequence of allocation sizes, each including its alignment padding. */
	dword checksum;
};

CHECK_OFFSET(s_pool_storage, flags, 0);
CHECK_OFFSET(s_pool_storage, base, 4);
CHECK_OFFSET(s_pool_storage, size, 8);
CHECK_OFFSET(s_pool_storage, checksum, 12);
CHECK_SIZE(s_pool_storage, 0x10);

extern s_pool_storage g_static_memory_pool;

#endif
