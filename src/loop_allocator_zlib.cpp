// @flags /O2 /Gr
/* zlib allocates and frees its working memory through these two callbacks.
   zlib_block_compress and zlib_block_decompress borrow a temporary pool from the texture cache
   and pass the address of the pool pointer to the callbacks. They disable compaction
   so that allocated blocks stay in place. */

#include "base_definitions.h"
#include "loop_allocator.h"
#include "loop_allocator_zlib.h"

// Allocates a block for zlib from the temporary loop pool.
// On failure loop_allocate leaves pointer untouched, so the callback returns an uninitialized value.
// @retail 0x24f850
void *__stdcall loop_allocator_zalloc(void *pool_address, long count, long size)
{
	void *pointer;

	loop_allocate(*(s_loop_allocator **)pool_address, &pointer, count * size, NULL, 0);
	return pointer;
}

/* Returns a block to the temporary pool. The code of loop_free is written out here to match the original's. */
// @retail 0x24f880
void __stdcall loop_allocator_zfree(void *pool_address, void *address)
{
	s_loop_allocator *loop = *(s_loop_allocator **)pool_address;
	s_loop_block *block = (s_loop_block *)address - 1;

	loop->free += block->size;
	if (block->previous)
	{
		block->previous->next = block->next;
	}
	else
	{
		loop->first = block->next;
	}
	if (block->next)
	{
		block->next->previous = block->previous;
	}
	else
	{
		loop->last = block->previous;
	}
}
