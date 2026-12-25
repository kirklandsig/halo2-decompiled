// @flags /O2 /GL-
/* Havok pools blocks of up to 8192 bytes on free lists grouped by size.
   Small blocks share pages across size classes. Larger blocks use a page per batch. */

#include "base_definitions.h"
#include "havok_memory_pools.h"
#include "havok_text_stream.h"

/* The default handler for an oversized free triggers a breakpoint. */
void __cdecl havok_pool_on_oversized_free(void *address)
{
	__asm int 3
}
void (__cdecl *g_havok_pool_oversized_free_handler)(void *address) = havok_pool_on_oversized_free;

/* The text report says statistics are disabled even though get_statistics returns pool counters. */
// @retail 0x22c720
void c_havok_page_pool_allocator::print_statistics(long stream)
{
	((c_havok_text_stream *)stream)->havok_text_stream_write_formatted(
		"Statistics are disabled, please enable them in hkbase/config/hkConfigMemoryStats.h\n");
}

/* A 16-byte header before the returned address holds a marker, the requested size and the memory class. */
// @retail 0x22c740
void *c_havok_page_pool_allocator::allocate(long size, long memory_class)
{
	long *block = (long *)allocate_block(size + 16, memory_class);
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
	release_block(header, header[1] + 16, header[2]);
}

/* The stored size includes the alignment allowance. The last header word gives the byte offset
   from the original block to the aligned address so deallocate_aligned can recover the block. */
// @retail 0x22c7b0
void *c_havok_page_pool_allocator::allocate_aligned(long alignment, long size, long memory_class)
{
	long total = alignment + size;
	char *block = (char *)allocate_block(total + 16, memory_class);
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
	release_block((char *)address - header[-1], header[-3] + 16, header[-2]);
}

/* Take one block and put the rest of the batch on the free list. Stop once the batch covers
   256 bytes or the next block would reach the page limit. The last 64 bytes stay unused. */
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

/* Split a fresh page among blocks of one size and return the first block. */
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

/* Requests up to 512 bytes use the small size table. Larger requests index the table in 1024-byte
   steps to select blocks of 1024, 2048, 4096 or 8192 bytes.
   If all 118 pages are taken and a refill fails, the in-use count still includes the request. */
// @retail 0x22c830
void *c_havok_page_pool_allocator::allocate_block(long size, long memory_class)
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

/* A freed block holds the link to the next free block in its first word. */
// @retail 0x22ca00
void c_havok_page_pool_allocator::release_block(void *address, long size, long memory_class)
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

/* The four results are total page bytes including overhead, bytes in use rounded to class sizes,
   and the last two pool counters. */
// @retail 0x22ca70
void c_havok_page_pool_allocator::get_statistics(long statistics_out)
{
	long *statistics = (long *)statistics_out;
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
