/* zlib_block_compress and zlib_block_decompress borrow a temporary pool from the texture cache. */

#ifndef LOOP_ALLOCATOR_ZLIB_H
#define LOOP_ALLOCATOR_ZLIB_H

#include "loop_allocator.h"

// Reserve the allocator header and enough padding to align its first block.
enum
{
	k_zlib_pool_alignment = 16,
	k_zlib_pool_overhead = (long)sizeof(s_loop_allocator) + k_zlib_pool_alignment,
	k_zlib_cache_updates = 90
};

#define k_zlib_borrow_timeout_seconds 1.0f

/* The callback returns the pointer without checking whether the allocation succeeded. */
void *__stdcall loop_allocator_zalloc(void *pool_address, long count, long size);

void __stdcall loop_allocator_zfree(void *pool_address, void *address);

#endif
