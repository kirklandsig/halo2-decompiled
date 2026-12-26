/* The cache allocator in src/physical_memory.cpp tracks blocks of consecutive pages. It can evict old
   blocks to make room for new ones. The animation, geometry, texture, sound, vertex shader, decal vertex
   and font pixel caches each have an allocator and supply their own memory. */

#ifndef PHYSICAL_MEMORY_H
#define PHYSICAL_MEMORY_H

#include "base_definitions.h"
#include "data_array.h"

/* a block: its number of pages and its first page (offset), the handles of its neighbors in the list, which
   is in the order of the pages, and the allocator's clock when it was last used */
struct s_physical_block
{
	short salt;
	short unknown02;
	long pages;
	long offset;
	long next;
	long previous;
	long time;
};

/* the owner's callbacks for a block: it is about to be freed; whether it is busy and must stay; and its
   state, which the allocator stores but never asks for */
typedef void (__stdcall *physical_block_delete_proc)(long block_index);
typedef bool (__stdcall *physical_block_busy_proc)(long block_index);
typedef byte (__stdcall *physical_block_state_proc)(long block_index);

class c_data_allocator;

/* Which blocks physical_memory_allocator_reserve frees when it needs room. */
enum e_page_cache_choice
{
	_page_cache_frees_oldest,       /* and among those of an age the smallest */
	_page_cache_weighs_age_and_size,
	_page_cache_frees_fewest_pages  /* for their age */
};

/* The block data array follows the allocator in memory. The page size in bytes is 2 to the power page_shift.
   The clock advances each frame. For each age from
   0 to 7, limits records the smallest failed page count this frame. Age 0 bypasses the limit. */
struct s_page_cache_allocator
{
	void set_page_count(long pages);
	void block_delete(long handle);

	char name[0x20];
	physical_block_delete_proc delete_proc;
	physical_block_busy_proc busy_proc;
	physical_block_state_proc state_proc;
	long state;     /* an e_page_cache_choice */
	long page_count;
	long page_shift;
	long time;
	long first;
	long last;
	long limits[8];
	s_record_pool *blocks;
	dword signature;
	c_data_allocator *allocator;
};

void physical_memory_allocator_setup(s_page_cache_allocator *manager, const char *name, long page_count, long page_shift, long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc, physical_block_state_proc state_proc, c_data_allocator *allocator);

/* allocates an allocator with room for its blocks' data array, and builds it */
inline s_page_cache_allocator *physical_memory_new(const char *name, long page_count, long page_shift, long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc, physical_block_state_proc state_proc, c_data_allocator *allocator)
{
	s_page_cache_allocator *physical = (s_page_cache_allocator *)allocator->allocate(sizeof(s_page_cache_allocator) + sizeof(s_record_pool) + maximum_count * sizeof(s_physical_block) + ((maximum_count + 31) >> 5) * 4);

	physical_memory_allocator_setup(physical, name, page_count, page_shift, maximum_count, delete_proc, busy_proc, state_proc, allocator);
	return physical;
}

/* Counts pages in busy blocks and blocks whose age in ticks is at most age. */
long physical_memory_used_pages(s_page_cache_allocator *physical, long age);

/* Reserves enough pages for size bytes and returns the block handle or NONE. Busy blocks and blocks
   at most minimum_age ticks old stay in place. */
long __stdcall physical_memory_allocator_reserve(s_page_cache_allocator *physical, long size, long minimum_age);

/* Advances the clock past its maximum by resetting it to 257. Block ages advance one tick and
   are capped at 257 ticks. */
void physical_memory_reset_time(s_page_cache_allocator *physical);

/* Frees even busy blocks. */
void physical_memory_flush(s_page_cache_allocator *physical);

/* starts a new frame: the clock advances and the limits are lifted */
inline void physical_memory_new_frame(s_page_cache_allocator *physical)
{
	if (physical->time == 0x7fffffff)
	{
		physical_memory_reset_time(physical);
	}
	else
	{
		physical->time++;
	}
	physical->limits[0] = 0x7fffffff;
	physical->limits[1] = 0x7fffffff;
	physical->limits[2] = 0x7fffffff;
	physical->limits[3] = 0x7fffffff;
	physical->limits[4] = 0x7fffffff;
	physical->limits[5] = 0x7fffffff;
	physical->limits[6] = 0x7fffffff;
	physical->limits[7] = 0x7fffffff;
}

#endif
