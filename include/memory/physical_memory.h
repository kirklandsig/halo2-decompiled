/* The game's sound, animation, graphics and font caches keep their data in blocks of consecutive
   pages. Each cache supplies the memory and tells the allocator which blocks it can evict.
   Start at physical_memory_new, which sets up a cache, and at physical_memory_allocator_reserve, which finds room
   for a block. */

#ifndef PHYSICAL_MEMORY_H
#define PHYSICAL_MEMORY_H

#include "base_definitions.h"
#include "data_array.h"

enum
{
	k_page_cache_name_size = 0x20,
	k_page_cache_limit_count = 8,
	k_page_cache_maximum_time = 0x7fffffff,
	k_page_cache_unbounded_limit = 0x7fffffff,
	k_page_cache_bitmap_word_shift = 5,
	k_page_cache_bitmap_word_mask = 31
};

/* How physical_memory_allocator_reserve compares two runs of pages that both have room for a new block.
   The allocator frees blocks that overlap the requested pages at the start of the chosen run.
   The most recently used block in a run gives the age of the whole run. Free space counts as last
   used at time zero. */
enum e_page_cache_choice
{
	_page_cache_frees_oldest,       /* The smaller run wins ties. */
	_page_cache_weighs_age_and_size,  /* physical_memory_candidate_is_better decides. */
	_page_cache_frees_greatest_age_per_page  /* An older run can win with more pages. */
};

/* A block: a run of pages that holds one thing for its cache. The list of blocks follows page order and
   ends at NONE in either direction. */
struct s_physical_block
{
	short salt;
	short unknown02;
	long pages;
	long offset; /* First page, counted from the start of the cache. */
	long next;
	long previous;
	long time; /* Last use in cache ticks. The animation cache backdates advance reads by priority. */
};

/* The functions that a cache supplies. Each receives the handle of a block, its datum index in the block pool
   (data_array.h): the slot number in the low half and the block's salt in the high half.
   The cache can reclaim its data before deletion and protect a busy block from eviction.
   The allocator stores the state callback but never calls it. */
typedef void (__stdcall *physical_block_delete_proc)(long block_handle);
typedef bool (__stdcall *physical_block_busy_proc)(long block_handle);
typedef byte (__stdcall *physical_block_state_proc)(long block_handle);

/* The allocator of one cache: its functions, its clock and its list of blocks, whose pool lies right behind it.
   A page is 2 to the power page_shift bytes. A new frame advances the clock one tick. The animation cache can
   also advance it between allocation attempts. */
struct s_page_cache_allocator
{
	char name[k_page_cache_name_size];
	physical_block_delete_proc delete_proc;
	physical_block_busy_proc busy_proc;
	physical_block_state_proc state_proc;
	long choice;    /* an e_page_cache_choice */
	long page_count;
	long page_shift;
	long time;
	long first; /* Both handles are NONE when the cache is empty. */
	long last;
	/* Smallest failed page count this tick by minimum age. Nonpositive ages bypass the limit.
	   Ages 8 and up read the adjacent blocks pointer as a limit. Age 8 can also write it on failure. */
	long limits[k_page_cache_limit_count];
	s_record_pool *blocks;
	dword signature;
	c_data_allocator *allocator;

	/* Changes how many pages the cache has. Discards every block that extends past the new end, busy ones too. */
	void set_page_count(long pages);

	/* Frees a block. Calls the cache's delete function before unlinking the block and releasing its record. */
	void block_delete(long handle);
};

/* Starts an empty cache. The memory right behind cache must hold the pool, maximum_count block
   records and one bitmap bit per record, rounded up to a whole word. */
void physical_memory_allocator_setup(s_page_cache_allocator *cache,
	const char *name, long page_count, long page_shift,
	long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc,
	physical_block_state_proc state_proc, c_data_allocator *allocator);

/* Allocates a cache's allocator, block pool and bitmap in one piece and starts it empty. The cache supplies the
   memory for the pages themselves. */
inline s_page_cache_allocator *physical_memory_new(const char *name, long page_count, long page_shift,
	long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc,
	physical_block_state_proc state_proc, c_data_allocator *allocator)
{
	s_page_cache_allocator *cache = (s_page_cache_allocator *)allocator->allocate(
		sizeof(s_page_cache_allocator) + sizeof(s_record_pool) + maximum_count * sizeof(s_physical_block) +
		((maximum_count + k_page_cache_bitmap_word_mask) >> k_page_cache_bitmap_word_shift) *
			(long)sizeof(dword));

	physical_memory_allocator_setup(cache, name, page_count, page_shift, maximum_count,
		delete_proc, busy_proc, state_proc, allocator);
	return cache;
}

/* Returns the number of pages in busy blocks and in blocks at most age ticks old. This function and the
   reservation function compare the last use plus the age limit with the current tick as unsigned values.
   A backdated time that stays negative after the addition also counts as recent. */
long physical_memory_used_pages(s_page_cache_allocator *cache, long age);

/* Reserves enough consecutive pages for size bytes and returns the block handle or NONE.
   Busy blocks and blocks that count as recent under the age test above stay in place.
   The age limit is minimum_age ticks. If the record pool is still full after making room
   for the pages, the oldest eligible block is freed for its record. */
long __stdcall physical_memory_allocator_reserve(s_page_cache_allocator *cache, long size, long minimum_age);

/* Starts the clock again at 257 when it has reached its maximum, and moves the last use of every block back with
   it. Blocks less than 256 ticks old age by one tick. All other blocks become 257 ticks old. */
void physical_memory_reset_time(s_page_cache_allocator *cache);

/* Frees every block in the cache, including busy blocks. */
void physical_memory_flush(s_page_cache_allocator *cache);

/* Advances the clock and clears all failed request sizes for the new frame. */
inline void physical_memory_new_frame(s_page_cache_allocator *cache)
{
	if (cache->time == k_page_cache_maximum_time)
	{
		physical_memory_reset_time(cache);
	}
	else
	{
		cache->time++;
	}
	cache->limits[0] = k_page_cache_unbounded_limit;
	cache->limits[1] = k_page_cache_unbounded_limit;
	cache->limits[2] = k_page_cache_unbounded_limit;
	cache->limits[3] = k_page_cache_unbounded_limit;
	cache->limits[4] = k_page_cache_unbounded_limit;
	cache->limits[5] = k_page_cache_unbounded_limit;
	cache->limits[6] = k_page_cache_unbounded_limit;
	cache->limits[7] = k_page_cache_unbounded_limit;
}

#endif
