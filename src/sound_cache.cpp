// @flags /O2 /Gr
/* SOUND_CACHE.CPP: the sound cache: requesting, locking and loading the
   cache pages that hold sound data chunks */

#include "base_definitions.h"
#include <xtl.h>
#include "sound_cache.h"
#include "physical_memory.h"
#include "physical_memory_stages.h"
#include "data_array.h"
#include "async.h"

s_record_pool *g_sound_cache_entries;
dword g_sound_cache_memory;
s_sound_cache_allocator *g_sound_cache_allocator;

/* the cache page allocator is a physical memory allocator (physical_memory_allocator_reserve) */
long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority);

void sound_cache_load_chunk(s_sound_chunk *chunk, long owner);

static inline void sound_cache_page_touch(s_sound_cache_allocator *allocator, long index)
{
	((s_sound_cache_page *)allocator->pages->data)[index & 0xffff].last_used = allocator->time;
}

/* the sound cache request (sound_cache_request_part.cpp): flags bit 0 blocks until
   the chunk is loaded, bit 1 starts loading it, bit 2 locks it. Returns bit 1
   when loaded, bit 2 when locked, bit 0 while still loading.
   Standard convention (see docs/DECOMPILING.md):
   1. Retail keeps it __stdcall (all three arguments on the stack, ret 0xc).
      With the marker this body matches byte for byte; without it LTCG moves
      the arguments into registers.
   2. No data or code in retail holds its address. Its seven callers
      (sound_playback_request_chunk 0x125f10 0x1268e0 0x129f20 0x12a450 sound_request_first_chunks 0x2ae500) are
      all LTCG code (each has register conventions of its own) and push all
      three arguments.
   3. Tried: taking each parameter's address keeps the arguments on the stack
      but changes the body (77 differences); /GL- on the file breaks the
      register convention of sound_cache_load_chunk; declaring it __stdcall alone does
      nothing under LTCG. */
// @retail 0x218850 standard
dword __stdcall sound_cache_chunk_acquire_page(long owner, s_sound_chunk *sound, dword flags)
{
	dword result = 0;
	bool block = (flags & 1) != 0;
	bool load = ((flags >> 1) & 1) != 0;
	bool lock = ((flags >> 2) & 1) != 0;

	if (sound->cache_index == NONE && owner != NONE && load)
	{
		sound_cache_load_chunk(sound, owner);
	}

	if (sound->cache_index != NONE)
	{
		sound_cache_page_touch(g_sound_cache_allocator, sound->cache_index);
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(sound->cache_index);

		if (block)
		{
			if (!entry->loaded)
			{
				while (!entry->loaded)
				{
					SwitchToThread();
				}
			}
		}

		if (entry->loaded)
		{
			if (!entry->used)
			{
				entry->used = 1;
			}
			result = 2;
		}

		if (lock)
		{
			entry->lock_count++;
			result |= 4;
		}
	}

	if (!(result & 2) && sound->cache_index != NONE)
	{
		result |= 1;
	}
	else
	{
		result &= ~1;
	}

	return result;
}

// @retail 0x218950
byte *sound_cache_chunk_get_data(s_sound_chunk *chunk)
{
	s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(chunk->cache_index);

	if (entry->reference_count < 0xff)
	{
		entry->reference_count++;
	}

	return (byte *)((SOUND_CACHE_PAGE(chunk->cache_index)->offset << g_sound_cache_allocator->page_shift) + g_sound_cache_memory);
}

// Allocates cache space for a sound chunk and queues a read rounded up to a full sector.
// @retail 0x218a10
void sound_cache_load_chunk(s_sound_chunk *chunk, long owner)
{
	long index = physical_memory_allocator_reserve((s_physical_object *)g_sound_cache_allocator, (chunk->size_flags & 0x3fffffff), 0);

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

		dword size = (chunk->size_flags & 0x3fffffff);
		if (size & 0x1ff)
		{
			size = (size | 0x1ff) + 1;
		}
		cache_file_queue_location_read(chunk->file_offset, size, buffer, NULL, (bool *)&entry->loaded, 5, 4);
	}
}

/* ---- the cache's life: its entries (g_sound_cache_entries) and page allocator (g_sound_cache_allocator) ---- */

extern c_data_allocator *g_memory_virtual_allocator;
long async_count_pending_tasks(void);

PRIVATE void __stdcall sound_cache_entry_delete(long entry_index);
PRIVATE bool __stdcall sound_cache_entry_busy(long entry_index);

static inline s_physical_object *sound_cache_pages(void)
{
	return (s_physical_object *)g_sound_cache_allocator;
}

// @retail 0x2185d0
void sound_cache_initialize(void)
{
	s_physical_object *physical;

	g_sound_cache_entries = data_new_inlined("xbox sound", 0x200, sizeof(s_sound_cache_entry), 0, g_memory_virtual_allocator);
	physical = physical_memory_new("xbox sound cache", 0xc0, 0xe, 0x200,
		sound_cache_entry_delete, sound_cache_entry_busy, NULL, g_memory_virtual_allocator);
	physical->state = 2;
	g_sound_cache_allocator = (s_sound_cache_allocator *)physical;
	g_sound_cache_memory = (dword)physical_memory_malloc_fixed(0x300000, PAGE_READWRITE);
}

/* sound_cache_destroy_pools, the cache's dispose, is in src/sound_cache_dispose.cpp (/Ob1) */

PRIVATE inline bool sound_cache_iterator_next(s_data_datum_iterator *arg_0, s_record_pool *volatile *arg_1)
{
	long local_1 = *(long volatile *)&arg_0->index + 1;
	byte *local_2 = NULL;
	if (local_1 >= 0)
	{
		s_record_pool *local_0 = *(s_record_pool *volatile *)&arg_0->data;
		local_1 = data_next_absolute_index_inlined(local_0, local_1);
		if (local_1 != NONE)
		{
			s_record_pool *local_3 = *arg_1;
			local_2 = local_3->data + local_3->size * local_1;
			*(long volatile *)&arg_0->index = local_1;
			arg_0->datum_index = (*(short *)local_2 << 16) | local_1;
		}
	}
	arg_0->datum = local_2;
	return local_2 != NULL;
}

static inline bool sound_cache_wait_has_expired(dword arg_0, dword arg_1, dword arg_2)
{
	return arg_0 - arg_1 >= arg_2;
}

// Waits up to five seconds in total for busy chunks, frees their pages and invalidates the cache.
// @retail 0x2186f0
void sound_cache_unload_map(void)
{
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
			async_globals.tasks_added = async_count_pending_tasks();
			dword now = GetTickCount();
			cache = g_sound_cache_entries;
			if (sound_cache_wait_has_expired(now, start_time, 5000))
				break;
		}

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

// @retail 0x218810
void sound_cache_new_frame(void)
{
	physical_memory_new_frame(sound_cache_pages());
}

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
		if (!entry->loaded)
			busy = true;
	}
	return busy;
}

// @retail 0x2189e0
PRIVATE void __stdcall sound_cache_entry_delete(long entry_index)
{
	SOUND_CACHE_ENTRY(entry_index)->chunk->cache_index = NONE;
	record_pool_release(g_sound_cache_entries, entry_index);
}
