/* zlib allocates and frees its working memory through these two callbacks. zlib_block_compress and
   zlib_block_decompress borrow a temporary pool from the texture cache for each run. */

#ifndef LOOP_ALLOCATOR_ZLIB_H
#define LOOP_ALLOCATOR_ZLIB_H

#include "loop_allocator.h"

/* How long zlib_block_compress and zlib_block_decompress try to borrow the pool. Each of the first
   k_zlib_cache_updates failures updates the texture cache, which can free pages, and tries again.
   Later failures try again only until the timeout, which counts from the first attempt. */
enum { k_zlib_cache_updates = 90 };

#define k_zlib_borrow_timeout_seconds 1.0f

/* Requests count items of size bytes each from the allocator at *pool_address. Returns the block address
   on success. If allocation fails, the returned pointer is uninitialized. */
void *__stdcall loop_allocator_zalloc(void *pool_address, long count, long size);

/* Frees the block returned by loop_allocator_zalloc at address. pool_address points to the pool pointer.
   Unlinks the block and credits its full size back to the pool. */
void __stdcall loop_allocator_zfree(void *pool_address, void *address);

#endif
