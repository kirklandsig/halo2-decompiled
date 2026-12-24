// @flags /O2 /arch:SSE /Gr
/* The allocator behind the game's caches (physical_memory.h): it finds pages for a new block, frees old
   blocks to make room, and keeps the blocks in a list in the order of their pages. */

#include "base_definitions.h"
#include <string.h>
#include <xmmintrin.h>
#include "globals.h"
#include "data_array.h"
#include "physical_memory.h"

// Sets up an allocator without blocks. The data array of maximum_count blocks is built right behind manager,
// which must have room for it (physical_memory_new).
// @retail 0x13d170
void physical_memory_allocator_setup(s_physical_object *manager, const char *name, long page_count, long page_shift, long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc, physical_block_state_proc state_proc, c_data_allocator *allocator)
{
	s_record_pool *data = (s_record_pool *)(manager + 1);

	record_pool_initialize_in_place(data, name, maximum_count, sizeof(s_physical_block), 0, g_memory_noop_allocator);
	data->valid = 1;
	record_pool_release_all(data);

	memset(manager, 0, sizeof(s_physical_object));
	strncpy(manager->name, name, 0x20);
	manager->name[0x1f] = 0;
	manager->delete_proc = delete_proc;
	manager->busy_proc = busy_proc;
	manager->state_proc = state_proc;
	manager->page_count = page_count;
	manager->page_shift = page_shift;
	manager->first = NONE;
	manager->blocks = data;
	manager->time = 1;
	manager->signature = 0x77656565;
	manager->state = 0;
	manager->allocator = allocator;
	manager->last = NONE;
	for (long i = 0; i < 8; i++)
		manager->limits[i] = 0x7fffffff;
}

// Restarts the clock at 0x101, for use when it has reached 0x7fffffff. The blocks keep their ages, but one
// older than 0x100 ticks gets the time 0.
// @retail 0x13d230
void physical_memory_reset_time(s_physical_object *physical)
{
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = physical->blocks;
	physical->time = 0x101;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		dword age = 0x7fffffff - block->time;

		if (age > 0x100)
		{
			block->time = 0;
		}
		else
		{
			block->time = 0x100 - age;
		}
	}
}

// Frees every block, busy ones too.
// @retail 0x13d2b0
void physical_memory_flush(s_physical_object *physical)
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

/* frees a block: tells the owner first, then takes the block off the list */
// @retail 0x13d830
void s_physical_object::block_delete(long handle)
{
	s_physical_block *entry = &((s_physical_block *)blocks->data)[handle & 0xffff];

	if (delete_proc)
		delete_proc(handle);

	if (entry->previous != NONE)
		((s_physical_block *)blocks->data)[entry->previous & 0xffff].next = entry->next;
	else
		first = entry->next;

	if (entry->next != NONE)
		((s_physical_block *)blocks->data)[entry->next & 0xffff].previous = entry->previous;
	else
		last = entry->previous;

	record_pool_release(blocks, handle);
}

/* moves the iterator to the next block of the data array, or returns null after the last one */
PRIVATE __forceinline byte *physical_memory_next_block(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long next_index = data_find_index(pool, iterator->index + 1);
	byte *record;
	if (next_index != NONE)
	{
		record = pool->data + pool->size * next_index;
		iterator->index = next_index;
		iterator->datum_index = (*(short *)record << 16) | next_index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		record = 0;
	}
	return record;
}

/* changes the number of pages, and frees the blocks that reach past the new end */
// @retail 0x13d8b0
void s_physical_object::set_page_count(long pages)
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

// Adds up the pages of the blocks that are busy or were used within the last age ticks of the clock.
// @retail 0x13d950
long physical_memory_used_pages(s_physical_object *physical, long age)
{
	long result = 0;
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = physical->blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if ((dword)(block->time + age) >= (dword)physical->time || physical->busy_proc && physical->busy_proc(iterator.datum_index))
		{
			result += block->pages;
		}
	}
	return result;
}

struct s_physical_block_view;
bool physical_memory_candidate_is_better(s_physical_object const *physical, s_physical_block_view const *a, s_physical_block_view const *b);

/* a place for a new block: it starts at the page offset, behind the block previous (NONE at the start of the
   list). time is the latest use of the blocks in it, and pages its length so far. */
struct s_block_candidate
{
	long previous;
	dword time;
	long offset;
	long pages;
};

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* a walk over the blocks: the current block and the iterator behind it */
struct s_physical_block_iterator
{
	s_physical_block *block;
	s_record_pool_iterator iterator;
};

/* the pages needed for size bytes, rounded up */
static inline long pages_for_size(s_physical_object const *physical, long size)
{
	long count = size >> physical->page_shift;
	if (size & ((1 << physical->page_shift) - 1))
		count++;
	return count;
}

/* whether the candidate was last used earlier than the best one, or at the same time and is smaller */
static __forceinline bool earlier_candidate(s_block_candidate const *candidate, s_block_candidate const *best)
{
	bool earlier = false;
	if (candidate->time < best->time || (candidate->time == best->time && candidate->pages < best->pages))
		earlier = true;
	return earlier;
}

/* gets the block with the handle current; at the end of the list there is none, and the free pages run up to
   boundary, the end of the allocator */
static __forceinline bool try_next_span(s_physical_object const *physical, long current,
	s_physical_block **block, long *boundary)
{
	if (current == NONE)
	{
		*boundary = physical->page_count;
		return false;
	}
	*block = &((s_physical_block *)physical->blocks->data)[current & 0xffff];
	return true;
}

/* Asks the owner whether a block is busy. The size and time for the candidates are read before that call; the
   scan reads the block again after it. */
static __forceinline bool check_occupied_block(s_physical_object const *physical, long current,
	s_physical_block const *block, long *segment_pages, dword *segment_time)
{
	*segment_time = block->time;
	*segment_pages = block->pages;
	return physical->busy_proc && physical->busy_proc(current);
}

// Gets a block for size bytes, freeing the blocks in its way, and returns its handle or NONE. Blocks that are
// busy or were used within the last type ticks of the clock stay. The scan goes through the pages in order
// and keeps every possible start in a ring of 256 candidates; when a candidate is long enough, it is compared
// with the best one so far. state says how: 0 prefers the place that was last used earlier, 1 asks
// physical_memory_candidate_is_better, any other value takes the fewest pages per tick of age. When the data
// array is full, the oldest block is freed for its entry. A request that failed sets a limit, and until the
// next frame requests with the same type and as many pages fail at once; type 0 is always tried. A type of 8
// or more uses the field behind the eight limits, blocks.
// @retail 0x13d370
long __stdcall physical_memory_allocator_reserve(s_physical_object *physical, long size, long type)
{
	long pages = pages_for_size(physical, size);
	long result = NONE;
	long limit_index = type < 0 ? 0 : (type > 8 ? 8 : type);
	if (pages < physical->limits[limit_index] || limit_index <= 0)
	{
		s_block_candidate candidates[256];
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
		while (offset < physical->page_count)
		{
			long next_tail = (tail + 1) % 256;
			if (next_tail != head)
			{
				s_block_candidate *candidate = &candidates[tail];
				candidate->previous = previous;
				candidate->offset = offset;
				candidate->time = 0;
				candidate->pages = 0;
				tail = next_tail;
			}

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
					if ((dword)(block->time + type) >= (dword)physical->time)
						busy = true;
					else if (!busy && (oldest == NONE || (dword)block->time < oldest_time))
					{
						oldest = current;
						oldest_time = block->time;
					}
					previous = current;
					current = block->next;
					offset = block->pages + block->offset;
					_mm_prefetch((char *)&((s_physical_block *)physical->blocks->data)[current & 0xffff], _MM_HINT_T0);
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

			for (long i = head; i != tail; i = (i + 1) % 256)
			{
				s_block_candidate *candidate = &candidates[i];
				_mm_prefetch((char *)&candidates[(i + 1) % 256], _MM_HINT_T0);
				if (segment_time > candidate->time)
					candidate->time = segment_time;
				candidate->pages += segment_pages;
				if (candidate->pages >= pages)
				{
					bool better = false;
					if (have_best)
					{
						switch (physical->state)
						{
						default:
							{
								long age = MAX(physical->time - candidate->time, 0);
								long best_age = MAX(physical->time - best.time, 0);
								better = best.pages * age > candidate->pages * best_age;
							}
							break;
						case 1:
							better = physical_memory_candidate_is_better(physical, (s_physical_block_view *)candidate, (s_physical_block_view *)&best);
							break;
						case 0:
							better = earlier_candidate(candidate, &best);
							break;
						}
					}
					if (!have_best || better)
					{
						best = *candidate;
						have_best = true;
					}
					head = (head + 1) % 256;
				}
			}
		}

		if (have_best)
		{
			s_physical_block_iterator blocks;
			blocks.iterator.data = physical->blocks;
			blocks.iterator.index = NONE;
			blocks.iterator.datum_index = NONE;
			while ((blocks.block = (s_physical_block *)data_iterator_next_inlined(&blocks.iterator)) != NULL)
			{
				if (blocks.block->offset < best.offset + pages && blocks.block->offset + blocks.block->pages > best.offset)
					physical->block_delete(blocks.iterator.datum_index);
			}
			if (physical->blocks->actual_count == physical->blocks->maximum_count && oldest != NONE)
			{
				if (best.previous == oldest)
					best.previous = ((s_physical_block *)physical->blocks->data)[oldest & 0xffff].previous;
				physical->block_delete(oldest);
			}

			result = record_pool_allocate(physical->blocks);
			if (result != NONE)
			{
				s_physical_block *blocks = (s_physical_block *)physical->blocks->data;
				s_physical_block *entry = &blocks[result & 0xffff];

				/* Link the successor first, then the predecessor. */
				if (best.previous == NONE)
				{
					if (physical->first == NONE)
					{
						entry->previous = NONE;
						physical->last = result;
					}
					else
					{
						s_physical_block *first = &blocks[physical->first & 0xffff];
						entry->previous = NONE;
						first->previous = result;
					}
				}
				else
				{
					long next = ((s_physical_block *)physical->blocks->data)[best.previous & 0xffff].next;
					if (next == NONE)
					{
						entry->previous = physical->last;
						physical->last = result;
					}
					else
					{
						s_physical_block *after = &((s_physical_block *)physical->blocks->data)[next & 0xffff];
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
					s_physical_block *before = &((s_physical_block *)physical->blocks->data)[best.previous & 0xffff];
					entry->next = before->next;
					before->next = result;
				}

				entry->offset = best.offset;
				entry->pages = pages;
				entry->time = physical->time;
			}
		}
		if (result == NONE && type == limit_index)
			physical->limits[limit_index] = physical->limits[limit_index] > pages ? pages : physical->limits[limit_index];
	}
	return result;
}

