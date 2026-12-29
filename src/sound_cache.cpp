// @flags /O2 /Gr
/* The sound cache loads chunks from the map's cache file or its dependencies into 3 megabytes
   of memory. It reports which chunks are present and protects those in use from replacement.
   Start at sound_cache_chunk_acquire_page for playback. See sound_cache_initialize for how
   each entry shares its handle with the block of pages holding its samples. */

#include "base_definitions.h"
#include <xtl.h>
#include "sound_cache.h"
#include "physical_memory.h"
#include "physical_memory_stages.h"
#include "data_array.h"
#include "async.h"
#include "cache_file_reads.h"
#include "record_pool.h"
#include "globals.h"

enum
{
	k_sound_cache_read_priority = 4,
	k_maximum_sound_cache_references = 0xff,
	k_sound_cache_page_count = 192,
	k_sound_cache_page_shift = 14,	/* 16 kilobytes */
	k_maximum_sound_cache_entries = 512,
	k_sound_cache_unload_wait_milliseconds = 5000
};

s_record_pool *g_sound_cache_entries;	/* one entry for each chunk in the cache */
dword g_sound_cache_memory;	/* address of the sample memory */
s_sound_cache_allocator *g_sound_cache_allocator;	/* hands out blocks of pages in that memory */

void sound_cache_load_chunk(s_sound_chunk *chunk, long owner);

/* Dates the last use of a chunk, given its cache index, by the allocator's clock. */
static inline void sound_cache_page_touch(s_sound_cache_allocator *allocator, long index)
{
	((s_sound_cache_page *)allocator->pages->data)[index & k_record_pool_index_mask].last_used = allocator->time;
}

/* Returns a chunk's cache status, optionally requesting a load if given a sound tag index, waiting for the read or
   locking the entry. Each acquisition refreshes the entry's age. A chunk can be locked while still loading.
   Even a short read sets _sound_cache_read_finished_flag on acquisition. */
// @retail 0x218850 standard
dword __stdcall sound_cache_chunk_acquire_page(long owner, s_sound_chunk *chunk, dword flags)
{
	dword result = 0;
	bool wait_for_load = (flags & _sound_cache_wait_flag) != 0;
	bool load = ((flags >> (long)_sound_cache_load_bit) & 1) != 0;
	bool lock = ((flags >> (long)_sound_cache_lock_bit) & 1) != 0;

	// Only a sound with a tag can start a read.
	if (chunk->cache_index == NONE && owner != NONE && load)
	{
		sound_cache_load_chunk(chunk, owner);
	}

	if (chunk->cache_index != NONE)
	{
		sound_cache_page_touch(g_sound_cache_allocator, chunk->cache_index);
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);

		// A caller waiting for samples yields until the read finishes.
		if (wait_for_load)
		{
			if (!entry->read_finished)
			{
				while (!entry->read_finished)
				{
					SwitchToThread();
				}
			}
		}

		if (entry->read_finished)
		{
			if (!entry->used)
			{
				entry->used = 1;
			}
			result = _sound_cache_read_finished_flag;
		}

		if (lock)
		{
			entry->lock_count++;
			result |= _sound_cache_locked_flag;
		}
	}

	// A chunk without a cache entry never counts as loading.
	if (!(result & _sound_cache_read_finished_flag) && chunk->cache_index != NONE)
	{
		result |= _sound_cache_loading_flag;
	}
	else
	{
		result &= ~_sound_cache_loading_flag;
	}

	return result;
}

// Returns the memory of a cached chunk without waiting for the read and counts a reference to it, up to 255.
// The caller gives the reference back by lowering the entry's reference_count.
// @retail 0x218950
byte *sound_cache_chunk_get_data(s_sound_chunk *chunk)
{
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);

	if (entry->reference_count < k_maximum_sound_cache_references)
	{
		entry->reference_count++;
	}

	return (byte *)((SOUND_CACHE_PAGE(chunk->cache_index)->offset << g_sound_cache_allocator->page_shift) + g_sound_cache_memory);
}

// Finds room for a chunk in the cache and queues the read of it, in whole sectors of 512 bytes. Without room
// the chunk stays unloaded.
// @retail 0x218a10
void sound_cache_load_chunk(s_sound_chunk *chunk, long owner)
{
	long index = physical_memory_allocator_reserve((s_page_cache_allocator *)g_sound_cache_allocator,
		SOUND_CHUNK_SIZE(chunk), 0);

	if (index != NONE)
	{
		byte *buffer = (byte *)((SOUND_CACHE_PAGE(index)->offset << g_sound_cache_allocator->page_shift) + g_sound_cache_memory);
		datum_new_at_index_with_salt(g_sound_cache_entries, index);
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(index);
		chunk->cache_index = index;
		entry->owner = owner;
		entry->chunk = chunk;
		entry->lock_count = 0;
		entry->reference_count = 0;
		entry->used = 0;

		// The cache reserves the sample bytes, but the file read ends on a sector boundary.
		dword size = SOUND_CHUNK_SIZE(chunk);
		if (size & (k_cache_file_sector_size - 1))
		{
			size = (size | (k_cache_file_sector_size - 1)) + 1;
		}
		// The async queue clears read_finished on submission and sets it when the read task finishes.
		cache_file_queue_location_read(chunk->file_offset, size, buffer, NULL, (bool *)&entry->read_finished,
			_async_category_sounds, k_sound_cache_read_priority);
	}
}

PRIVATE void __stdcall sound_cache_entry_delete(long entry_index);
PRIVATE bool __stdcall sound_cache_entry_busy(long entry_index);

/* Returns the cache's allocator with its full type. */
static inline s_page_cache_allocator *sound_cache_pages(void)
{
	return (s_page_cache_allocator *)g_sound_cache_allocator;
}

// Creates the sound cache and allocates memory for its entries and samples.
// Each cache entry shares its handle with the block that holds its samples.
// @retail 0x2185d0
void sound_cache_initialize(void)
{
	s_page_cache_allocator *physical;

	g_sound_cache_entries = data_new_inlined("xbox sound", k_maximum_sound_cache_entries,
		sizeof(s_sound_cache_entry),
		0, g_memory_virtual_allocator);
	physical = physical_memory_new("xbox sound cache", k_sound_cache_page_count, k_sound_cache_page_shift,
		k_maximum_sound_cache_entries,
		sound_cache_entry_delete, sound_cache_entry_busy, NULL, g_memory_virtual_allocator);
	physical->choice = _page_cache_frees_greatest_age_per_page;
	g_sound_cache_allocator = (s_sound_cache_allocator *)physical;
	g_sound_cache_memory = (dword)physical_memory_malloc_fixed(k_sound_cache_page_count << k_sound_cache_page_shift, PAGE_READWRITE);
}

/* Advances to the next occupied slot and returns true if it finds one. It finds the slot through
   iterator->data and reads its entry through pool_reference. It saves the entry in iterator->datum
   or sets it to NULL at the end. The volatile accesses and the second pointer to the pool match
   the original's code. */
PRIVATE inline bool sound_cache_iterator_next(s_data_datum_iterator *iterator, s_record_pool *volatile *pool_reference)
{
	long absolute_index = *(long volatile *)&iterator->index + 1;
	byte *element = NULL;
	if (absolute_index >= 0)
	{
		s_record_pool *iterated_pool = *(s_record_pool *volatile *)&iterator->data;
		absolute_index = data_next_absolute_index_inlined(iterated_pool, absolute_index);
		if (absolute_index != NONE)
		{
			s_record_pool *element_pool = *pool_reference;
			element = element_pool->data + element_pool->size * absolute_index;
			*(long volatile *)&iterator->index = absolute_index;
			iterator->datum_index = (((s_sound_cache_entry *)element)->salt << k_record_pool_salt_shift) | absolute_index;
		}
	}
	iterator->datum = element;
	return element != NULL;
}

/* Tells whether duration milliseconds have passed since start_time. */
static inline bool sound_cache_wait_has_expired(dword now, dword start_time, dword duration)
{
	return now - start_time >= duration;
}

// Empties the sound cache when the map unloads. All busy chunks share one five-second wait.
// Once it expires, even chunks still in use are freed.
// @retail 0x2186f0
void sound_cache_unload_map(void)
{
	// The start time stays on the stack throughout polling to match the original's code.
	dword volatile start_time = GetTickCount();
	s_record_pool *cache = g_sound_cache_entries;
	s_data_datum_iterator iterator;
	iterator.data = cache;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_record_pool *volatile pool = iterator.data;
	while (sound_cache_iterator_next(&iterator, &pool))
	{
		while (sound_cache_entry_busy(iterator.datum_index))
		{
			// Recount the pending tasks during the wait, as the main loop does each frame.
			async_globals.tasks_added = async_count_pending_tasks();
			dword now = GetTickCount();
			cache = g_sound_cache_entries;
			if (sound_cache_wait_has_expired(now, start_time, k_sound_cache_unload_wait_milliseconds))
				break;
		}

		// The iterator slot holds the chunk while its block is deleted.
		iterator.datum = (byte *)((s_sound_cache_entry *)iterator.datum)->chunk;
		long cache_index = ((s_sound_chunk *)iterator.datum)->cache_index;
		if (cache_index != NONE)
		{
			sound_cache_pages()->block_delete(cache_index);
			cache = g_sound_cache_entries;
		}
	}
	cache->valid = false;
}

// Advances the clock that dates each use of a chunk and clears this frame's failed allocation sizes.
// @retail 0x218810
void sound_cache_new_frame(void)
{
	physical_memory_new_frame(sound_cache_pages());
}

// Returns true if a lock, a reference or an unfinished read protects the chunk from eviction.
// Map unload can still free a busy chunk once the shared wait expires.
// @retail 0x2189a0
PRIVATE bool __stdcall sound_cache_entry_busy(long entry_index)
{
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(entry_index);
	bool busy;
	if (entry->lock_count || entry->reference_count)
	{
		busy = true;
	}
	else
	{
		busy = false;
		if (!entry->read_finished)
			busy = true;
	}
	return busy;
}

// Marks a chunk as uncached when the allocator frees its block, then returns its entry to the pool.
// @retail 0x2189e0
PRIVATE void __stdcall sound_cache_entry_delete(long entry_index)
{
	SOUND_CACHE_ENTRY(entry_index)->chunk->cache_index = NONE;
	record_pool_release(g_sound_cache_entries, entry_index);
}
