// @flags /O2 /GL-
/* Havok pools blocks of up to 8192 bytes on free lists grouped by size.
   Small blocks share pages across size classes. Larger blocks use a page per batch. */

#include "base_definitions.h"
#include "havok_memory_pools.h"
#include "havok_text_stream.h"
#include "layout_checks.h"

struct s_havok_free_block
{
	long next;
};
CHECK_OFFSET(s_havok_free_block, next, 0);

enum
{
	k_pool_small_batch_size = 0x100
};

#define k_pool_block_header_size 16
#define k_pool_block_header_words 4
#define k_pool_live_block_marker 0x2345656
#define k_pool_freed_block_marker 0xdeadbeef
#define k_pool_page_size_shift 13
#define k_pool_small_page_usable_size 0x1fc0
#define k_pool_large_class_shift 10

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
	long *block = (long *)allocate_block(size + k_pool_block_header_size, memory_class);
	if (block)
	{
		block[1] = size;
		block[2] = memory_class;
		block[0] = k_pool_live_block_marker;
		return block + k_pool_block_header_words;
	}
	return 0;
}

// @retail 0x22c780
void c_havok_page_pool_allocator::deallocate(void *address)
{
	long *header = (long *)address - k_pool_block_header_words;
	header[0] = k_pool_freed_block_marker;
	release_block(header, header[1] + k_pool_block_header_size, header[2]);
}

/* The stored size includes the alignment allowance. The last header word gives the byte offset
   from the original block to the aligned address so deallocate_aligned can recover the block. */
// @retail 0x22c7b0
void *c_havok_page_pool_allocator::allocate_aligned(long alignment, long size, long memory_class)
{
	long total = alignment + size;
	char *block = (char *)allocate_block(total + k_pool_block_header_size, memory_class);
	if (block)
	{
		long *aligned = (long *)((unsigned long)(block + alignment + (k_pool_block_header_size - 1)) & ~(alignment - 1));
		aligned[-3] = total;
		aligned[-2] = memory_class;
		aligned[-4] = k_pool_live_block_marker;
		aligned[-1] = (char *)aligned - block;
		return aligned;
	}
	return 0;
}

// @retail 0x22c800
void c_havok_page_pool_allocator::deallocate_aligned(void *address)
{
	long *header = (long *)address;
	header[-4] = k_pool_freed_block_marker;
	release_block((char *)address - header[-1], header[-3] + k_pool_block_header_size, header[-2]);
}

/* The first block may end at the usable limit, 64 bytes before the page ends.
   Extra blocks must end before that limit. The batch stops growing once it covers 256 bytes.
   Both refills undo the decrements because the extra blocks were never in use. */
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
		if (pool->page_count >= k_pool_page_limit)
		{
			return 0;
		}
		unsigned long page = (long)&pool->pages[k_pool_pages_start_offset + (pool->page_count << k_pool_page_size_shift)];
		pool->current_page = page;
		pool->current_page_cursor = page;
		++pool->page_count;
		long page_limit = page + k_pool_small_page_usable_size;
		pool->current_page_end = page_limit;
		pool->pool_statistics[0]++;
	}
	result = (char *)pool->current_page_cursor;
	pool->current_page_cursor = pool->current_page_cursor + class_size;
	in_use = pool->in_use_counts[size_class].count;
	for (; k_pool_small_batch_size > offset; offset += class_size)
	{
		s_havok_free_block *block = (s_havok_free_block *)pool->current_page_cursor;
		if ((unsigned long)((long)block + class_size) >= (unsigned long)pool->current_page_end)
		{
			break;
		}
		pool->total_block_counts[size_class]++;
		pool->free_block_counts[size_class]++;
		pool->in_use_counts[size_class].count--;
		block->next = pool->free_lists[size_class];
		pool->free_lists[size_class] = (long)block;
		pool->current_page_cursor += class_size;
	}
	pool->in_use_counts[size_class].count = in_use;
	pool->total_block_counts[size_class]++;
	return result;
}

/* The large classes divide a full page evenly. The caller gets the first block and the rest go on the free list. */
static __forceinline void *havok_pool_refill_large_class(c_havok_page_pool_allocator *pool, long size_class)
{
	long class_size;
	char *result;
	long in_use;
	class_size = pool->class_sizes[size_class];
	if (pool->page_count < k_pool_page_limit)
	{
		result = (char *)&pool->pages[k_pool_pages_start_offset + (pool->page_count << k_pool_page_size_shift)];
		++pool->page_count;
		pool->pool_statistics[0]++;
		in_use = pool->in_use_counts[size_class].count;
		char *block = result + class_size;
		for (long offset = class_size; offset < k_pool_page_size; offset += class_size, block += class_size)
		{
			pool->total_block_counts[size_class]++;
			pool->free_block_counts[size_class]++;
			pool->in_use_counts[size_class].count--;
			((s_havok_free_block *)block)->next = pool->free_lists[size_class];
			pool->free_lists[size_class] = (long)block;
		}
		pool->in_use_counts[size_class].count = in_use;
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
	if (k_pool_page_size >= size)
	{
		long size_class;
		if (k_havok_small_request_limit >= size)
		{
			size_class = (signed char)small_classes[size];
		}
		else
		{
			size_class = large_classes[(size - 1) >> k_pool_large_class_shift];
		}
		s_havok_free_block *free_block = (s_havok_free_block *)free_lists[size_class];
		in_use_counts[size_class].count++;
		if (free_block)
		{
			free_lists[size_class] = free_block->next;
			free_block_counts[size_class]--;
			return free_block;
		}
		return k_havok_small_request_limit >= size ?
			havok_pool_refill_small_class(this, size_class) : havok_pool_refill_large_class(this, size_class);
	}
	return 0;
}

/* A freed block holds the link to the next free block in its first word. */
// @retail 0x22ca00
void c_havok_page_pool_allocator::release_block(void *address, long size, long memory_class)
{
	if (size <= k_pool_page_size)
	{
		long size_class;
		if (size <= k_havok_small_request_limit)
		{
			size_class = (signed char)small_classes[size];
		}
		else
		{
			size_class = large_classes[(size - 1) >> k_pool_large_class_shift];
		}
		free_block_counts[size_class]++;
		in_use_counts[size_class].count--;
		((s_havok_free_block *)address)->next = free_lists[size_class];
		free_lists[size_class] = (long)address;
	}
	else
	{
		g_havok_pool_oversized_free_handler(address);
	}
}

/* The four results are total page bytes including overhead, bytes counted at full class sizes
   including failed refills, and the last two pool counters. */
// @retail 0x22ca70
void c_havok_page_pool_allocator::get_statistics(long statistics_out)
{
	long *statistics = (long *)statistics_out;
	statistics[2] = pool_statistics[2];
	statistics[3] = pool_statistics[3];
	long used = 0;
	for (long i = 1; i < k_havok_page_class_count; i++)
	{
		used += in_use_counts[i].count * class_sizes[i];
	}
	statistics[0] = (page_size + page_overhead) * pool_statistics[0];
	statistics[1] = used;
}
