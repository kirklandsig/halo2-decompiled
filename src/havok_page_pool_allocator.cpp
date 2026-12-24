// @flags /O2 /GL-
/* HAVOK_PAGE_POOL_ALLOCATOR.CPP: Havok's pool memory (c_havok_page_pool_allocator,
   vtable 0x457620; havok_memory_pools.h). Blocks up to 0x2000 bytes come from
   per-size-class free lists, refilled from 0x2000-byte pages; each block
   handed out by allocate or allocate_aligned carries a 16-byte header */

#include "base_definitions.h"
#include "havok_memory_pools.h"
#include "havok_text_stream.h"

/* frees a block too large for the pool (havok_pool_on_oversized_free jumps to 0x1edf40's int 3 in retail) */
void __cdecl havok_pool_on_oversized_free(void *address)
{
	__asm int 3
}
void (__cdecl *g_havok_pool_oversized_free_handler)(void *address) = havok_pool_on_oversized_free;

/* the pool keeps no statistics: says so on the stream */
// @retail 0x22c720
void c_havok_page_pool_allocator::method6(long unknown)
{
	((c_havok_text_stream *)unknown)->havok_text_stream_write_formatted(
		"Statistics are disabled, please enable them in hkbase/config/hkConfigMemoryStats.h\n");
}

/* a block with a header: its size, its memory class and a marker */
// @retail 0x22c740
void *c_havok_page_pool_allocator::allocate(long size, long memory_class)
{
	long *block = (long *)allocate16(size + 16, memory_class);
	if (block)
	{
		block[1] = size;
		block[2] = memory_class;
		block[0] = 0x2345656;
		return block + 4;
	}
	return 0;
}

// @retail 0x22c780
void c_havok_page_pool_allocator::deallocate(void *address)
{
	long *header = (long *)address - 4;
	header[0] = 0xdeadbeef;
	deallocate16(header, header[1] + 16, header[2]);
}

/* as allocate, aligned; the header's last word is the block's offset */
// @retail 0x22c7b0
void *c_havok_page_pool_allocator::allocate_aligned(long alignment, long size, long memory_class)
{
	long total = alignment + size;
	char *block = (char *)allocate16(total + 16, memory_class);
	if (block)
	{
		long *aligned = (long *)((unsigned long)(block + alignment + 15) & ~(alignment - 1));
		aligned[-3] = total;
		aligned[-2] = memory_class;
		aligned[-4] = 0x2345656;
		aligned[-1] = (char *)aligned - block;
		return aligned;
	}
	return 0;
}

// @retail 0x22c800
void c_havok_page_pool_allocator::deallocate_aligned(void *address)
{
	long *header = (long *)address;
	header[-4] = 0xdeadbeef;
	deallocate16((char *)address - header[-1], header[-3] + 16, header[-2]);
}

/* takes a block from its size class's free list; an empty list gets the
   rest of the current page (up to 0x100 bytes of blocks) or, for a large
   class, a whole new page */
// a block of a size class whose free list is empty: cut from the current
// page (the rest of a small class's share going to its free list) or from a
// fresh page; none when the pages are used up
static __forceinline void *havok_pool_refill_small_class(c_havok_page_pool_allocator *pool, long size_class)
{
	long class_size;
	char *result;
	long in_use;
	class_size = pool->class_sizes[size_class];
	long offset;
	offset = class_size;
	if ((unsigned long)(pool->current_page_cursor + class_size) > (unsigned long)pool->current_page_end)
	{
		if (pool->page_count >= 0x76)
		{
			return 0;
		}
		unsigned long page = (long)&pool->pages[0x4010 + (pool->page_count << 13)];
		pool->current_page = page;
		pool->current_page_cursor = page;
		++pool->page_count;
		long page_limit = page + 0x1fc0;
		pool->current_page_end = page_limit;
		pool->pool_statistics[0]++;
	}
	result = (char *)pool->current_page_cursor;
	pool->current_page_cursor = pool->current_page_cursor + class_size;
	in_use = pool->in_use_counts[size_class].first;
	for (; 0x100 > offset; offset += class_size)
	{
		char *block = (char *)pool->current_page_cursor;
		if ((unsigned long)((long)block + class_size) >= (unsigned long)pool->current_page_end)
		{
			break;
		}
		pool->total_block_counts[size_class]++;
		pool->free_block_counts[size_class]++;
		pool->in_use_counts[size_class].first--;
		*(long *)block = pool->free_lists[size_class];
		pool->free_lists[size_class] = (long)block;
		pool->current_page_cursor += class_size;
	}
	pool->in_use_counts[size_class].first = in_use;
	pool->total_block_counts[size_class]++;
	return result;
}

static __forceinline void *havok_pool_refill_large_class(c_havok_page_pool_allocator *pool, long size_class)
{
	long class_size;
	char *result;
	long in_use;
	class_size = pool->class_sizes[size_class];
	if (pool->page_count < 0x76)
	{
		result = (char *)&pool->pages[0x4010 + (pool->page_count << 13)];
		++pool->page_count;
		pool->pool_statistics[0]++;
		in_use = pool->in_use_counts[size_class].first;
		char *block = result + class_size;
		for (long offset = class_size; offset < 0x2000; offset += class_size, block += class_size)
		{
			pool->total_block_counts[size_class]++;
			pool->free_block_counts[size_class]++;
			pool->in_use_counts[size_class].first--;
			*(long *)block = pool->free_lists[size_class];
			pool->free_lists[size_class] = (long)block;
		}
		pool->in_use_counts[size_class].first = in_use;
		pool->total_block_counts[size_class]++;
		return result;
	}
	return 0;
}

// @retail 0x22c830
void *c_havok_page_pool_allocator::allocate16(long size, long memory_class)
{
	if (0x2000 >= size)
	{
		long size_class;
		if (0x200 >= size)
		{
			size_class = (signed char)small_classes[size];
		}
		else
		{
			size_class = large_classes[(size - 1) >> 10];
		}
		long *free_block = (long *)free_lists[size_class];
		in_use_counts[size_class].first++;
		if (free_block)
		{
			free_lists[size_class] = *free_block;
			free_block_counts[size_class]--;
			return free_block;
		}
		return 0x200 >= size ? havok_pool_refill_small_class(this, size_class) : havok_pool_refill_large_class(this, size_class);
	}
	return 0;
}
/* returns a block to its size class's free list */
// @retail 0x22ca00
void c_havok_page_pool_allocator::deallocate16(void *address, long size, long memory_class)
{
	if (size <= 0x2000)
	{
		long size_class;
		if (size <= 0x200)
		{
			size_class = (signed char)small_classes[size];
		}
		else
		{
			size_class = large_classes[(size - 1) >> 10];
		}
		free_block_counts[size_class]++;
		in_use_counts[size_class].first--;
		*(long *)address = free_lists[size_class];
		free_lists[size_class] = (long)address;
	}
	else
	{
		g_havok_pool_oversized_free_handler(address);
	}
}

/* fills four longs: the pages' size, the bytes in use, and two counters */
// @retail 0x22ca70
void c_havok_page_pool_allocator::method7(long unknown)
{
	long *statistics = (long *)unknown;
	statistics[2] = pool_statistics[2];
	statistics[3] = pool_statistics[3];
	long used = 0;
	for (long i = 1; i < 17; i++)
	{
		used += in_use_counts[i].first * class_sizes[i];
	}
	statistics[0] = (page_size + page_overhead) * pool_statistics[0];
	statistics[1] = used;
}
