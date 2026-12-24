// @flags /O2 /Gr
/* zlib_block_compress and zlib_block_decompress borrow a temporary pool from the texture cache.
   They pass the address of the pool pointer to these callbacks and disable compaction
   so that allocated blocks stay in place. */

#include "base_definitions.h"
#include "loop_allocator.h"

bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

// The callback returns the pointer without checking whether the allocation succeeded.
// @retail 0x24f850
void *__stdcall loop_allocator_zalloc(void *opaque, long count, long size)
{
	void *pointer;

	loop_allocate(*(s_loop_allocator **)opaque, &pointer, count * size, NULL, 0);
	return pointer;
}

/* The callback inlines loop_free to match the original's code. */
// @retail 0x24f880
void __stdcall loop_allocator_zfree(void *opaque, void *address)
{
	s_loop_allocator *loop = *(s_loop_allocator **)opaque;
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
