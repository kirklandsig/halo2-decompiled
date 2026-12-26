// @flags /O2 /Ob1 /arch:SSE /Gr
/* A loop allocator is a pool of memory that keeps its blocks in address order. The object pool can move blocks
   together to recover space. The voice and UI pools keep addresses fixed and reuse gaps.
   loop_allocate chooses the place of a new block. A block that can move remembers the caller's pointer as its
   owner, and loop_compact updates that pointer after a move. */

#include "base_definitions.h"
#include "globals.h"
#include "loop_allocator.h"
#include <xtl.h>
#include <string.h>

#define LOOP_SIGNATURE 0x706f6f6c /* 'pool' */
#define LOOP_BLOCK_SIGNATURE 0x68656164 /* 'head' */
#define k_loop_alignment 16
#define k_loop_alignment_mask 15

// Returns the first byte of a block. The list links point to the regular header even when a debug header comes first.
static inline byte *loop_block_get_address(s_loop_allocator *loop, s_loop_block *block)
{
	byte *address = (byte *)block;

	if (loop->debug_headers)
	{
		address -= sizeof(s_loop_block_debug_header);
	}
	return address;
}

// Returns the size of all headers in front of a block's data.
static inline long loop_block_header_size(s_loop_allocator *loop)
{
	long size = sizeof(s_loop_block);

	if (loop->debug_headers)
	{
		size = sizeof(s_loop_block) + sizeof(s_loop_block_debug_header);
	}
	return size;
}

// Copies a string, cut short if necessary, and always ends it with a zero.
static inline char *string_copy_bounded(char *destination, char const *source, dword size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// Sets up an empty pool behind its header in the caller's storage. Only the pool counts toward size.
// @retail 0x18e250
void loop_allocator_initialize(s_loop_allocator *loop, long size, const char *name, c_memory_source *source)
{
	memset(loop, 0, sizeof(*loop));
	loop->signature = LOOP_SIGNATURE;
	string_copy_bounded(loop->name, name, sizeof(loop->name));
	loop->source = source;
	loop->base = (byte *)(((dword)loop + sizeof(*loop) + k_loop_alignment_mask) & ~k_loop_alignment_mask);
	loop->size = size;
	loop->free = size;
	loop->first = NULL;
	loop->last = NULL;
	loop->disables_compaction = false;
	loop->reuses_gaps = false;
	loop->debug_headers = false;
}

// Allocates and initializes a loop allocator with an aligned pool after its header.
// A null source selects the virtual memory allocator.
// @retail 0x18e1f0
s_loop_allocator *loop_allocator_create(long size, c_memory_source *source, const char *name)
{
	if (!source)
	{
		source = (c_memory_source *)g_memory_virtual_allocator;
	}

	long allocation_size = size + k_loop_allocator_overhead;
	s_loop_allocator *loop = (s_loop_allocator *)source->allocate(allocation_size);
	if (loop)
	{
		loop_allocator_initialize(loop, size, name, source);
	}
	return loop;
}

// Clears the header and returns the storage to its memory source. Only pools with a source can end this way.
// @retail 0x18e230
void loop_allocator_destroy(s_loop_allocator *loop)
{
	c_memory_source *source = loop->source;

	memset(loop, 0, sizeof(*loop));
	source->release(loop);
}

// Writes the headers of a new block, links it between its neighbors and returns it. The caller supplies a free
// span including the headers and sets the owner after insertion.
// @retail 0x18e4f0
inline s_loop_block *loop_block_insert(s_loop_allocator *loop, byte *address, long size, char const *file, long line,
	s_loop_block *previous, s_loop_block *next)
{
	s_loop_block *block = (s_loop_block *)(loop->debug_headers ? address + sizeof(s_loop_block_debug_header) : address);
	s_loop_block_debug_header *header = loop->debug_headers ? (s_loop_block_debug_header *)block - 1 : NULL;

	if (header)
	{
		header->signature = LOOP_BLOCK_SIGNATURE;
		header->file = file;
		header->line = line;
		header->time = GetTickCount();
	}

	block->size = size;
	block->next = next;
	block->previous = previous;
	if (!previous)
	{
		loop->first = block;
	}
	else
	{
		previous->next = block;
	}
	if (!next)
	{
		loop->last = block;
	}
	else
	{
		next->previous = block;
	}
	return block;
}

// Inserts a block after the last one and returns it, or null if the space there is too small. The requested
// size includes the headers. Free space before the last block cannot help here.
// @retail 0x18e560
s_loop_block *loop_allocate_at_end(s_loop_allocator *loop, long size, char const *file, long line)
{
	s_loop_block *last = loop->last;
	s_loop_block *result = NULL;
	byte *address;

	if (!last)
	{
		address = loop->base;
	}
	else
	{
		address = loop_block_get_address(loop, last) + last->size;
	}

	if (address + size <= loop->base + loop->size)
	{
		result = loop_block_insert(loop, address, size, file, line, last, NULL);
	}
	return result;
}

// Inserts a block before the first one and returns it, or null if the space there is too small. The free space
// at the front ends before the first block's optional debug header.
// @retail 0x18e600
s_loop_block *loop_allocate_at_start(s_loop_allocator *loop, long size, char const *file, long line)
{
	s_loop_block *result = NULL;
	byte *end;

	if (!loop->first)
	{
		dword pool_size = loop->size;
		end = loop->base + pool_size;
	}
	else
	{
		end = (byte *)loop->first;
		if (loop->debug_headers)
		{
			end -= sizeof(s_loop_block_debug_header);
		}
	}

	byte *address = loop->base;
	if (address + size <= end)
	{
		result = loop_block_insert(loop, address, size, file, line, NULL, loop->first);
	}
	return result;
}

// Inserts a block in the first gap large enough between two blocks and returns it, or null if there is none.
// The caller checks the ends separately.
// The indirect access to loop and the common exit match the original's code.
// @retail 0x18e690
s_loop_block *loop_allocate_in_gap(s_loop_allocator *loop, long size, char const *file, long line)
{
	s_loop_allocator *const *loop_reference = &loop;
	s_loop_block *block = (*loop_reference)->first;
	s_loop_block *result = NULL;
	s_loop_block *next = NULL;

	if (block)
	{
		do
		{
			next = block->next;
			if (next)
			{
				byte *next_address = loop_block_get_address(loop, next);
				byte *address = loop_block_get_address(loop, block) + block->size;
				if (address + size <= next_address)
				{
					result = loop_block_insert(loop, address, size, file, line, block, next);
					goto finish_search;
				}
			}
			block = next;
		} while (next);
		goto finish_search;
	}
	finish_search:
	return result;
}

// Allocates a block for size bytes of data and stores the address of the data in *pointer. Without room it returns
// false and leaves *pointer unchanged. The placement functions above take the size of the whole block, with its
// headers and padding. By default, new blocks go at the end. Pools that reuse gaps try interior gaps first, then
// the start and finally the end. If blocks can move, the caller must keep the pointer slot alive so compaction can
// update it.
// @retail 0x18e2b0
bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line)
{
	long block_size = loop_block_header_size(loop) + size;
	s_loop_block *block;

	if (block_size & k_loop_alignment_mask)
	{
		block_size = (block_size | k_loop_alignment_mask) + 1;
	}

	if (loop->reuses_gaps)
	{
		block = loop_allocate_in_gap(loop, block_size, file, line);
		if (!block)
		{
			block = loop_allocate_at_start(loop, block_size, file, line);
		}
		if (!block)
		{
			block = loop_allocate_at_end(loop, block_size, file, line);
		}
	}
	else
	{
		block = loop_allocate_at_end(loop, block_size, file, line);
	}

	if (block)
	{
		block->owner = loop->disables_compaction ? NULL : pointer;
		loop->free -= block->size;
		*pointer = block + 1;
		return true;
	}
	return false;
}

// Unlink the block without moving its neighbors or clearing the caller's pointer.
// @retail 0x18e430
void loop_free(s_loop_allocator *loop, void **pointer)
{
	s_loop_block *block = (s_loop_block *)*pointer - 1;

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

// Resizes a block in place if it fits, otherwise moves it and updates the caller's pointer.
// With debug headers the last block has one debug header's worth of space less for resizing in place.
// If the replacement allocation fails, it returns false and the original block stays intact.
// @retail 0x18e340
bool loop_reallocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line)
{
	bool result = false;
	// After a move, the pool pointer is read indirectly, as in the gap search, to match the original's code.
	s_loop_allocator *const *loop_reference = &loop;
	s_loop_block *block = (s_loop_block *)*pointer - 1;
	long block_size = loop_block_header_size(loop) + size;

	if (block_size & k_loop_alignment_mask)
	{
		block_size = (block_size | k_loop_alignment_mask) + 1;
	}

	byte *end = (byte *)block->next;
	if (!end)
	{
		end = loop->base + loop->size;
	}

	if ((byte *)block + block_size <= end)
	{
		loop->free += block->size - block_size;
		block->size = block_size;
		if (loop->debug_headers)
		{
			s_loop_block_debug_header *header = (s_loop_block_debug_header *)block - 1;
			if (header)
			{
				header->file = file;
				header->line = line;
				header->time = GetTickCount();
			}
		}
		result = true;
	}
	else
	{
		void *new_pointer;
		if (loop_allocate(loop, &new_pointer, size, file, line))
		{
			memcpy(new_pointer, *pointer, block->size - loop_block_header_size(loop));
			loop_free(loop, pointer);
			// Future moves must update the caller's pointer after new_pointer goes out of scope.
			((s_loop_block *)new_pointer - 1)->owner = (*loop_reference)->disables_compaction ? NULL : pointer;
			*pointer = new_pointer;
			result = true;
		}
	}
	return result;
}

// Pack the live blocks against the start of the pool, leaving one free span at the end.
// Each moved block carries its debug header and supplies the pointer to update.
// @retail 0x18e470
void loop_compact(s_loop_allocator *loop)
{
	if (!loop->disables_compaction && loop->first)
	{
		byte *address = loop->base;
		s_loop_block *previous = NULL;
		s_loop_block *block = loop->first;

		do
		{
			byte *block_address = loop_block_get_address(loop, block);
			if (block_address > address)
			{
				memmove(address, block_address, block->size);
				block_address = address;
				block = (s_loop_block *)address;
				if (loop->debug_headers)
				{
					block = (s_loop_block *)(address + sizeof(s_loop_block_debug_header));
				}
				// The repeated test matches the original's code.
				if (loop->disables_compaction)
				{
					block->owner = NULL;
				}
				else
				{
					*block->owner = block + 1;
				}
			}
			block->previous = previous;
			if (previous)
			{
				previous->next = block;
			}
			else
			{
				loop->first = block;
			}
			address = block_address + block->size;
			previous = block;
			block = block->next;
		} while (block);

		previous->next = block;
		loop->last = previous;
	}
}
