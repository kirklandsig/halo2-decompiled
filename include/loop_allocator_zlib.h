/* zlib_block_compress and zlib_block_decompress borrow a temporary pool from the texture cache. */

#ifndef LOOP_ALLOCATOR_ZLIB_H
#define LOOP_ALLOCATOR_ZLIB_H

#include "loop_allocator.h"

/* The pool includes the allocator header and room to align its first block. */
enum
{
	k_zlib_pool_alignment = 16,
	k_zlib_pool_overhead = (long)sizeof(s_loop_allocator) + k_zlib_pool_alignment,
	k_zlib_cache_updates = 90
};

#define k_zlib_borrow_timeout_seconds 1.0f

/* Requests count items of size bytes each from the allocator at *pool_address. Returns the block address
   on success. If allocation fails, the returned pointer is uninitialized. */
void *__stdcall loop_allocator_zalloc(void *pool_address, long count, long size);

/* Unlinks a block returned by the allocator and credits its full size back to the pool. */
void __stdcall loop_allocator_zfree(void *pool_address, void *address);

#endif
