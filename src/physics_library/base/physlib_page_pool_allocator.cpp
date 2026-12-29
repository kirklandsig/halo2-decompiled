// @flags /O2 /GL-
/* The physics library pools blocks of up to 8192 bytes on free lists grouped by size.
   allocate_block serves every request. It takes a free block of the right size class or cuts a new batch
   from a page. Small blocks share pages across size classes. Larger blocks use a page per batch.
   allocate and allocate_aligned call it and put a header in front of the block, so that the caller can free
   the block without its size. release_block has no header to read and needs the size.
   get_statistics reports page and block usage. print_statistics only says that statistics are disabled. */

#include "base_definitions.h"
#include "physlib_memory_pools.h"
#include "physlib_text_stream.h"
#include "layout_checks.h"

struct s_physlib_free_block
{
	long next;
};
CHECK_OFFSET(s_physlib_free_block, next, 0);

enum
{
	k_pool_small_batch_size = 0x100,
	k_pool_pages_taken = 0 /* Index in pool_statistics of the number of pages in use. */
};

#define k_pool_block_header_size 16
#define k_pool_live_block_marker 0x2345656
#define k_pool_freed_block_marker 0xdeadbeef
#define k_pool_page_size_shift 13
#define k_pool_small_page_usable_size 0x1fc0
#define k_pool_large_class_shift 10

/* The 16 bytes in front of the address that allocate or allocate_aligned returns. */
struct s_physlib_pool_block_header
{
	unsigned long marker; /* Allocation writes k_pool_live_block_marker. Deallocation writes k_pool_freed_block_marker
	                         before release_block puts the free list link in the first word of the raw block.
	                         For an unaligned allocation that link replaces the marker. */
	long size; /* Requested bytes, with the alignment allowance but without this header. */
	long memory_class;
	long aligned_offset; /* Bytes from the start of the block to the returned address. Only allocate_aligned sets it. */
};
CHECK_SIZE(s_physlib_pool_block_header, k_pool_block_header_size);

/* The default handler for an oversized free triggers a breakpoint. */
void __cdecl physlib_pool_on_oversized_free(void *address)
{
	__asm int 3
}
void (__cdecl *g_physlib_pool_oversized_free_handler)(void *address) = physlib_pool_on_oversized_free;

/* Writes a message to the stream saying that statistics are disabled.
   get_statistics still returns the pool counters. */
// @retail 0x22c720
void c_physlib_page_pool_allocator::print_statistics(long stream)
{
	((c_physlib_text_stream *)stream)->physlib_text_stream_write_formatted(
		"Statistics are disabled, please enable them in hkbase/config/hkConfigMemoryStats.h\n");
}

/* Gives a block that deallocate can free without its size.
   The header before the returned address holds a marker, the requested size and the memory class. */
// @retail 0x22c740
void *c_physlib_page_pool_allocator::allocate(long size, long memory_class)
{
	s_physlib_pool_block_header *block =
		(s_physlib_pool_block_header *)allocate_block(size + k_pool_block_header_size, memory_class);
	if (block)
	{
		block->size = size;
		block->memory_class = memory_class;
		block->marker = k_pool_live_block_marker;
		return block + 1;
	}
	return 0;
}

/* Marks the header as freed and gives a block from allocate back to its free list. */
// @retail 0x22c780
void c_physlib_page_pool_allocator::deallocate(void *address)
{
	s_physlib_pool_block_header *header = (s_physlib_pool_block_header *)address - 1;
	header->marker = k_pool_freed_block_marker;
	release_block(header, header->size + k_pool_block_header_size, header->memory_class);
}

/* Gives a block whose address is a multiple of alignment, a power of two. The header lies just before that address.
   The stored size includes the alignment allowance. The last header word gives the byte offset
   from the original block to the aligned address so deallocate_aligned can recover the block. */
// @retail 0x22c7b0
void *c_physlib_page_pool_allocator::allocate_aligned(long alignment, long size, long memory_class)
{
	long total = alignment + size;
	char *block = (char *)allocate_block(total + k_pool_block_header_size, memory_class);
	if (block)
	{
		s_physlib_pool_block_header *aligned = (s_physlib_pool_block_header *)(
			(unsigned long)(block + alignment + (k_pool_block_header_size - 1)) & ~(alignment - 1));
		aligned[-1].size = total;
		aligned[-1].memory_class = memory_class;
		aligned[-1].marker = k_pool_live_block_marker;
		aligned[-1].aligned_offset = (char *)aligned - block;
		return aligned;
	}
	return 0;
}

/* Marks the header as freed and gives a block from allocate_aligned back to its free list. */
// @retail 0x22c800
void c_physlib_page_pool_allocator::deallocate_aligned(void *address)
{
	s_physlib_pool_block_header *aligned = (s_physlib_pool_block_header *)address;
	aligned[-1].marker = k_pool_freed_block_marker;
	release_block((char *)address - aligned[-1].aligned_offset, aligned[-1].size + k_pool_block_header_size,
		aligned[-1].memory_class);
}

/* Cuts a batch of small blocks from the current page, or from a new page if not even one fits.
   The caller gets the first block and the others go on the free list.
   Returns null if the current page cannot fit one block and all pages are taken.
   The first block may end at the usable limit, 64 bytes before the page ends.
   Extra blocks must end before that limit. The batch stops growing once it covers 256 bytes.
   The loop counts each extra block out of use, although it never was in use. Both refills therefore put
   in_use_counts back to its value from before the loop. */
static __forceinline void *physlib_pool_refill_small_class(c_physlib_page_pool_allocator *pool, long size_class)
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
		pool->pool_statistics[k_pool_pages_taken]++;
	}
	result = (char *)pool->current_page_cursor;
	pool->current_page_cursor = pool->current_page_cursor + class_size;
	in_use = pool->in_use_counts[size_class].count;
	for (; k_pool_small_batch_size > offset; offset += class_size)
	{
		s_physlib_free_block *block = (s_physlib_free_block *)pool->current_page_cursor;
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

/* Cuts a new page into large blocks. The large classes divide a full page evenly. The caller gets the first
   block and the rest go on the free list. Returns null when all pages are taken. */
static __forceinline void *physlib_pool_refill_large_class(c_physlib_page_pool_allocator *pool, long size_class)
{
	long class_size;
	char *result;
	long in_use;
	class_size = pool->class_sizes[size_class];
	if (pool->page_count < k_pool_page_limit)
	{
		result = (char *)&pool->pages[k_pool_pages_start_offset + (pool->page_count << k_pool_page_size_shift)];
		++pool->page_count;
		pool->pool_statistics[k_pool_pages_taken]++;
		in_use = pool->in_use_counts[size_class].count;
		char *block = result + class_size;
		for (long offset = class_size; offset < k_pool_page_size; offset += class_size, block += class_size)
		{
			pool->total_block_counts[size_class]++;
			pool->free_block_counts[size_class]++;
			pool->in_use_counts[size_class].count--;
			((s_physlib_free_block *)block)->next = pool->free_lists[size_class];
			pool->free_lists[size_class] = (long)block;
		}
		pool->in_use_counts[size_class].count = in_use;
		pool->total_block_counts[size_class]++;
		return result;
	}
	return 0;
}

/* Gives a block of at least size bytes from the free list of its size class, and refills the class when its list
   is empty. Returns null above 8192 bytes or if the refill fails.
   Requests up to 512 bytes use the small size table. Larger requests index the table in 1024-byte
   steps to select blocks of 1024, 2048, 4096 or 8192 bytes.
   If all 118 pages are taken and a refill fails, the in-use count still includes the request. */
// @retail 0x22c830
void *c_physlib_page_pool_allocator::allocate_block(long size, long memory_class)
{
	if (k_pool_page_size >= size)
	{
		long size_class;
		if (k_physlib_small_request_limit >= size)
		{
			size_class = (signed char)small_classes[size];
		}
		else
		{
			size_class = large_classes[(size - 1) >> k_pool_large_class_shift];
		}
		s_physlib_free_block *free_block = (s_physlib_free_block *)free_lists[size_class];
		in_use_counts[size_class].count++;
		if (free_block)
		{
			free_lists[size_class] = free_block->next;
			free_block_counts[size_class]--;
			return free_block;
		}
		return k_physlib_small_request_limit >= size ?
			physlib_pool_refill_small_class(this, size_class) : physlib_pool_refill_large_class(this, size_class);
	}
	return 0;
}

/* Puts a block back on the free list of its size class. The caller gives the size it asked for.
   A freed block holds the link to the next free block in its first word. */
// @retail 0x22ca00
void c_physlib_page_pool_allocator::release_block(void *address, long size, long memory_class)
{
	if (size <= k_pool_page_size)
	{
		long size_class;
		if (size <= k_physlib_small_request_limit)
		{
			size_class = (signed char)small_classes[size];
		}
		else
		{
			size_class = large_classes[(size - 1) >> k_pool_large_class_shift];
		}
		free_block_counts[size_class]++;
		in_use_counts[size_class].count--;
		((s_physlib_free_block *)address)->next = free_lists[size_class];
		free_lists[size_class] = (long)address;
	}
	else
	{
		g_physlib_pool_oversized_free_handler(address);
	}
}

/* Writes four numbers. The first gives total page bytes including overhead.
   The second counts blocks in use at their full class sizes, including requests whose refills fail.
   The last two pool counters stay zero. */
// @retail 0x22ca70
void c_physlib_page_pool_allocator::get_statistics(long statistics_out)
{
	long *statistics = (long *)statistics_out;
	statistics[2] = pool_statistics[2];
	statistics[3] = pool_statistics[3];
	long used = 0;
	for (long i = 1; i < k_physlib_page_class_count; i++)
	{
		used += in_use_counts[i].count * class_sizes[i];
	}
	statistics[0] = (page_size + page_overhead) * pool_statistics[k_pool_pages_taken];
	statistics[1] = used;
}
