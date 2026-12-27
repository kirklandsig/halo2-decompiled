// @flags /O2 /arch:SSE /Gr
/* The allocator behind the game's caches (physical_memory.h): it finds consecutive pages for a new block, frees
   old blocks to make room, and keeps the blocks in a list in the order of their pages.
   A page is the smallest unit of space the cache allocates. physical_memory_used_pages counts pages
   still in use or too recent to reclaim. Start at physical_memory_allocator_reserve, at the end,
   which compares the possible runs of pages. */

#include "base_definitions.h"
#include <string.h>
#include <xmmintrin.h>
#include "globals.h"
#include "data_array.h"
#include "physical_memory.h"
#include "record_pool.h"
#include "layout_checks.h"
#include "physical_memory_candidates.h"
#include "value_limits.h"

enum
{
	k_page_cache_signature = 0x77656565,
	k_page_cache_initial_time = 1,
	k_page_cache_reset_time = 0x101,
	k_page_cache_retained_age = 0x100,
	k_candidate_ring_size = 256,
	k_block_alignment_bits = 0
};

// Sets up an allocator without blocks. The data array of maximum_count blocks is built right behind manager,
// which must have room for it (physical_memory_new).
// @retail 0x13d170
void physical_memory_allocator_setup(s_page_cache_allocator *manager, const char *name, long page_count, long page_shift,
	long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc,
	physical_block_state_proc state_proc, c_data_allocator *allocator)
{
	s_record_pool *block_pool = (s_record_pool *)(manager + 1);

	record_pool_initialize_in_place(block_pool, name, maximum_count, sizeof(s_physical_block),
		k_block_alignment_bits, g_memory_noop_allocator);
	block_pool->valid = 1;
	record_pool_release_all(block_pool);

	memset(manager, 0, sizeof(s_page_cache_allocator));
	strncpy(manager->name, name, sizeof(manager->name));
	manager->name[(long)sizeof(manager->name) - 1] = 0;
	manager->delete_proc = delete_proc;
	manager->busy_proc = busy_proc;
	manager->state_proc = state_proc;
	manager->page_count = page_count;
	manager->page_shift = page_shift;
	manager->first = NONE;
	manager->blocks = block_pool;
	manager->time = k_page_cache_initial_time;
	manager->signature = k_page_cache_signature;
	manager->choice = _page_cache_frees_oldest;
	manager->allocator = allocator;
	manager->last = NONE;
	for (long i = 0; i < k_page_cache_limit_count; i++)
		manager->limits[i] = k_page_cache_unbounded_limit;
}

// Starts the clock again at 257 when it has reached its maximum, and moves the blocks' times back with it.
// Recent blocks age one tick and blocks already 256 ticks old or older share timestamp zero.
// @retail 0x13d230
void physical_memory_reset_time(s_page_cache_allocator *physical)
{
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = physical->blocks;
	physical->time = k_page_cache_reset_time;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		dword age = k_page_cache_maximum_time - block->time;

		if (age > k_page_cache_retained_age)
		{
			block->time = 0;
		}
		else
		{
			block->time = k_page_cache_retained_age - age;
		}
	}
}

// Frees every block, busy ones too.
// @retail 0x13d2b0
void physical_memory_flush(s_page_cache_allocator *physical)
{
	s_record_pool_iterator iterator;

	iterator.data = physical->blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		physical->block_delete(iterator.datum_index);
	}
}

// Frees a block. If a deletion callback is present, it notifies the owner before unlinking the block from its
// neighbors.
// @retail 0x13d830
void s_page_cache_allocator::block_delete(long handle)
{
	s_physical_block *entry = &((s_physical_block *)blocks->data)[handle & k_record_pool_index_mask];

	if (delete_proc)
		delete_proc(handle);

	if (entry->previous != NONE)
		((s_physical_block *)blocks->data)[entry->previous & k_record_pool_index_mask].next = entry->next;
	else
		first = entry->next;

	if (entry->next != NONE)
		((s_physical_block *)blocks->data)[entry->next & k_record_pool_index_mask].previous = entry->previous;
	else
		last = entry->previous;

	record_pool_release(blocks, handle);
}

// Moves the iterator to the next occupied record and returns it, or NULL after the last one. Records come in
// the order of their slots, so set_page_count can delete the current block and go on.
PRIVATE __forceinline byte *physical_memory_next_block(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long next_index = data_find_index(pool, iterator->index + 1);
	byte *record;
	if (next_index != NONE)
	{
		record = pool->data + pool->size * next_index;
		iterator->index = next_index;
		// The salt forms the high half of the block handle. It is read as a short to match the original's code.
		// Direct member access changes the code in set_page_count.
		iterator->datum_index = (*(short *)(record + (long)offsetof(s_physical_block, salt)) << k_record_pool_salt_shift) | next_index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		record = 0;
	}
	return record;
}

// Frees every block that extends past the new end, then sets the number of pages in the cache.
// @retail 0x13d8b0
void s_page_cache_allocator::set_page_count(long pages)
{
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)physical_memory_next_block(&iterator)) != NULL)
	{
		if (block->offset + block->pages > pages)
		{
			block_delete(iterator.datum_index);
		}
	}
	page_count = pages;
}

// Counts pages in busy blocks and blocks that pass the age test.
// The test compares the last use plus age with the current tick as unsigned values.
// An animation read backdated below zero can count as recent if the sum is still negative.
// @retail 0x13d950
long physical_memory_used_pages(s_page_cache_allocator *physical, long age)
{
	long used_pages = 0;
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = physical->blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if ((dword)(block->time + age) >= (dword)physical->time ||
			physical->busy_proc && physical->busy_proc(iterator.datum_index))
		{
			used_pages += block->pages;
		}
	}
	return used_pages;
}

/* A walk over all blocks of a cache: the current block and the iterator that found it. */
struct s_physical_block_iterator
{
	s_physical_block *block;
	s_record_pool_iterator iterator;
};

// Returns how many pages size bytes occupy. Even a partial page occupies a whole page.
static inline long pages_for_size(s_page_cache_allocator const *physical, long size)
{
	long count = size >> physical->page_shift;
	if (size & ((1 << physical->page_shift) - 1))
		count++;
	return count;
}

// Returns true if candidate is older than best or equally old and smaller.
// The most recent use of any block determines the span's age. Free space counts as time zero.
static __forceinline bool earlier_candidate(s_block_candidate const *candidate, s_block_candidate const *best)
{
	bool earlier = false;
	if (candidate->time < best->time || (candidate->time == best->time && candidate->pages < best->pages))
		earlier = true;
	return earlier;
}

/* Looks up the block with the handle current and returns true. At the end of the list it returns false and
   sets boundary to the end of the page range instead. */
static __forceinline bool try_next_span(s_page_cache_allocator const *physical, long current,
	s_physical_block **block, long *boundary)
{
	if (current == NONE)
	{
		*boundary = physical->page_count;
		return false;
	}
	*block = &((s_physical_block *)physical->blocks->data)[current & k_record_pool_index_mask];
	return true;
}

/* Returns whether the block's owner calls it busy. Writes the block's size and time before asking.
   The scan reads the block again after the call. */
static __forceinline bool check_occupied_block(s_page_cache_allocator const *physical, long current,
	s_physical_block const *block, long *segment_pages, dword *segment_time)
{
	*segment_time = block->time;
	*segment_pages = block->pages;
	return physical->busy_proc && physical->busy_proc(current);
}

// Reserves enough consecutive pages for size bytes and returns a block handle or NONE. A span is a run of pages
// that starts at a gap or at a block. The scan goes through the cache once and grows many spans side by side.
// It compares each with the best so far as soon as the span has enough pages. Busy blocks and blocks
// at most minimum_age ticks old end every span that reaches them. The age test compares unsigned values.
// A backdated time that stays negative after adding minimum_age also protects the block.
// The allocator frees the blocks that overlap the chosen pages. If the pool is still full, it frees
// the oldest eligible block for its record.
// @retail 0x13d370
long __stdcall physical_memory_allocator_reserve(s_page_cache_allocator *physical, long size, long minimum_age)
{
	long pages = pages_for_size(physical, size);
	long result = NONE;

	// Skip requests at least as large as a failure this tick. Nonpositive ages bypass the limit.
	// The clamp includes index 8, one past limits. Ages 8 and up read the adjacent blocks pointer.
	// Only age 8 can also overwrite it on failure.
	long limit_index = minimum_age < 0 ? 0 :
		(minimum_age > k_page_cache_limit_count ? k_page_cache_limit_count : minimum_age);
	if (pages < physical->limits[limit_index] || limit_index <= 0)
	{
		// One slot stays empty to distinguish a full ring from an empty one.
		s_block_candidate candidates[k_candidate_ring_size];
		s_block_candidate best;
		long oldest = NONE;
		bool have_best = false;
		long tail;
		long head;
		tail = head = 0;
		long offset = 0;
		long current = physical->first;
		long previous = NONE;
		dword oldest_time;

		// Start a candidate at each gap or block boundary while the ring has room.
		while (offset < physical->page_count)
		{
			long next_tail = (tail + 1) % k_candidate_ring_size;
			if (next_tail != head)
			{
				s_block_candidate *candidate = &candidates[tail];
				candidate->previous = previous;
				candidate->offset = offset;
				candidate->time = 0;
				candidate->pages = 0;
				tail = next_tail;
			}

			// A gap contributes pages with time zero. A block contributes its last use.
			long segment_pages;
			dword segment_time;
			s_physical_block *block;
			long boundary;
			if (!try_next_span(physical, current, &block, &boundary))
			{
				segment_time = 0;
				segment_pages = boundary - offset;
				offset = boundary;
			}
			else
			{
				if (offset == block->offset)
				{
					bool busy = check_occupied_block(physical, current, block, &segment_pages, &segment_time);
					if ((dword)(block->time + minimum_age) >= (dword)physical->time)
						busy = true;
					else if (!busy && (oldest == NONE || (dword)block->time < oldest_time))
					{
						oldest = current;
						oldest_time = block->time;
					}
					previous = current;
					current = block->next;
					offset = block->pages + block->offset;
					_mm_prefetch((char *)&((s_physical_block *)physical->blocks->data)[current & k_record_pool_index_mask], _MM_HINT_T0);
					// No pending span can cross a protected block.
					if (busy)
					{
						head = tail;
						continue;
					}
				}
				else
				{
					segment_time = 0;
					segment_pages = block->offset - offset;
					offset = block->offset;
				}
			}

			// Extend every pending span. Score it once, as soon as it fits the request.
			for (long i = head; i != tail; i = (i + 1) % k_candidate_ring_size)
			{
				s_block_candidate *candidate = &candidates[i];
				_mm_prefetch((char *)&candidates[(i + 1) % k_candidate_ring_size], _MM_HINT_T0);
				if (segment_time > candidate->time)
					candidate->time = segment_time;
				candidate->pages += segment_pages;
				if (candidate->pages >= pages)
				{
					bool better = false;
					if (have_best)
					{
						switch (physical->choice)
						{
						default:
							// Compare age per page without dividing.
							{
								long age = MAX(physical->time - candidate->time, 0);
								long best_age = MAX(physical->time - best.time, 0);
								better = best.pages * age > candidate->pages * best_age;
							}
							break;
						case _page_cache_weighs_age_and_size:
							better = physical_memory_candidate_is_better(physical, candidate, &best);
							break;
						case _page_cache_frees_oldest:
							better = earlier_candidate(candidate, &best);
							break;
						}
					}
					if (!have_best || better)
					{
						best = *candidate;
						have_best = true;
					}
					// Earlier starts have at least as many pages, so the spans that fit
					// always come off the head of the ring.
					head = (head + 1) % k_candidate_ring_size;
				}
			}
		}

		if (have_best)
		{
			// Evict only blocks overlapping the requested pages, even if the span was larger.
			s_physical_block_iterator blocks;
			blocks.iterator.data = physical->blocks;
			blocks.iterator.index = NONE;
			blocks.iterator.datum_index = NONE;
			while ((blocks.block = (s_physical_block *)data_iterator_next_inlined(&blocks.iterator)) != NULL)
			{
				if (blocks.block->offset < best.offset + pages && blocks.block->offset + blocks.block->pages > best.offset)
					physical->block_delete(blocks.iterator.datum_index);
			}

			/* If the pool is still full, free the oldest eligible block for its record. */
			if (physical->blocks->actual_count == physical->blocks->maximum_count && oldest != NONE)
			{
				if (best.previous == oldest)
					best.previous = ((s_physical_block *)physical->blocks->data)[oldest & k_record_pool_index_mask].previous;
				physical->block_delete(oldest);
			}

			// Insert the new record in page order.
			result = record_pool_allocate(physical->blocks);
			if (result != NONE)
			{
				s_physical_block *blocks = (s_physical_block *)physical->blocks->data;
				s_physical_block *entry = &blocks[result & k_record_pool_index_mask];

				// Update the successor or the tail before linking the predecessor.
				if (best.previous == NONE)
				{
					if (physical->first == NONE)
					{
						entry->previous = NONE;
						physical->last = result;
					}
					else
					{
						s_physical_block *first = &blocks[physical->first & k_record_pool_index_mask];
						entry->previous = NONE;
						first->previous = result;
					}
				}
				else
				{
					long next = ((s_physical_block *)physical->blocks->data)[best.previous & k_record_pool_index_mask].next;
					if (next == NONE)
					{
						entry->previous = physical->last;
						physical->last = result;
					}
					else
					{
						s_physical_block *after = &((s_physical_block *)physical->blocks->data)[next & k_record_pool_index_mask];
						entry->previous = after->previous;
						after->previous = result;
					}
				}
				if (best.previous == NONE)
				{
					entry->next = physical->first;
					physical->first = result;
				}
				else
				{
					s_physical_block *before = &((s_physical_block *)physical->blocks->data)[best.previous & k_record_pool_index_mask];
					entry->next = before->next;
					before->next = result;
				}

				entry->offset = best.offset;
				entry->pages = pages;
				entry->time = physical->time;
			}
		}

		// Remember the smallest failed request for this age until the next cache tick.
		if (result == NONE && minimum_age == limit_index)
			physical->limits[limit_index] = physical->limits[limit_index] > pages ? pages : physical->limits[limit_index];
	}
	return result;
}

