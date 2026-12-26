/* zlib_block_compress and zlib_block_decompress borrow a temporary pool from the texture cache. */

#ifndef LOOP_ALLOCATOR_ZLIB_H
#define LOOP_ALLOCATOR_ZLIB_H

/* The callback returns the pointer without checking whether the allocation succeeded. */
void *__stdcall loop_allocator_zalloc(void *pool_address, long count, long size);

void __stdcall loop_allocator_zfree(void *pool_address, void *address);

#endif
