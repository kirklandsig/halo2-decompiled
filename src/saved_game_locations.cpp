// @flags /O2 /Gr
// The game keeps signed-in profiles accessible while the file cache is absent.
// When the cache returns, each profile needs a file index for the new generation.

#include "base_definitions.h"
#include "loop_allocator.h"
#include "saved_game_storage.h"
#include <xtl.h>
#include <string.h>
#include "saved_game_locations.h"
#include "saved_game_cache_allocation.h"
#include "input_gamepads.h"
#include "saved_game_profile_references.h"
#include "game_memory_stage_callbacks.h"

// The c_physical_memory_source constructor sets unknown04 to 2. Both callers set it again to match the original's code.
enum { k_physical_memory_source_default = 2 };

void *g_saved_game_storage_cache;

// Zero in the device bits identifies the hard disk.
static inline long saved_game_pack_file_index(long generation, short slot, bool is_builtin, long type)
{
	long handle =
		((generation & k_saved_game_index_generation_mask) <<
			(k_saved_game_index_generation_shift - k_saved_game_index_slot_shift)) |
		(slot & k_saved_game_index_slot_mask);

	if (is_builtin)
		handle |= 1 << (k_saved_game_index_builtin_bit - k_saved_game_index_slot_shift);
	return (handle << k_saved_game_index_slot_shift) | SAVED_GAME_INDEX_TYPE(type);
}

// Find the signed-in profile in the new cache and replace its old file index.
// @retail 0x2170e0
long saved_game_refresh_profile_index(long file_index)
{
	// Taking the address keeps the file index on the stack.
	(void)&file_index;
	long result = NONE;
	if (g_saved_game_storage_globals.has_retained_locations)
	{
		// A disk profile must have a retained entry. The directory comparison below assumes we found it.
		s_saved_game_cached_profile *cached = NULL;
		for (long i = 0; i < g_saved_game_storage_globals.table.count; i++)
		{
			long retained_index = (long)g_saved_game_storage_globals.table.entries[i].file_index;
			if (retained_index != NONE && retained_index == file_index)
			{
				cached = &g_saved_game_storage_globals.table.entries[i];
				break;
			}
		}

		// Built-in slots are stable. Disk entries can move when the drive is scanned again.
		long type = SAVED_GAME_INDEX_TYPE(file_index);
		if (SAVED_GAME_INDEX_IS_BUILTIN(file_index))
		{
			result = saved_game_pack_file_index(saved_game_storage_get_cache()->generation,
				(short)(file_index >> k_saved_game_index_slot_shift), true, type);
		}
		else
		{
			char drive;
			if (g_saved_game_storage_cache && memory_unit_get_drive_letter(k_saved_game_hard_disk, &drive))
			{
				s_saved_game_location_iterator iterator;
				iterator.table = &saved_game_storage_get_cache()->locations;
				iterator.index = 0;
				s_saved_game_file_location location;
				location.name[0] = 0;
				location.display_name[0] = 0;
				while (saved_game_location_iterator_get(&iterator, &location))
				{
					long slot = iterator.index++;

					if (location.type != type)
						continue;
					if (strncmp(((s_saved_game_file_location const *)cached->location)->name,
						location.name, sizeof(location.name)))
						continue;
					result = saved_game_pack_file_index(saved_game_storage_get_cache()->generation, (short)slot,
						false, type);
					break;
				}
			}
		}

		// Drop the old index even if the file has disappeared. Only the index is needed in the new
		// entry until the next cache disposal fills in the location.
		saved_game_forget_profile_index(file_index);
		if (result != NONE)
		{
			g_saved_game_storage_globals.table.count++;
			g_saved_game_storage_globals.table.entries[g_saved_game_storage_globals.table.count - 1].file_index =
				(void *)result;
		}
	}
	else
	{
		// Without a retained directory we can only use indices from this generation.
		long generation = saved_game_storage_get_cache()->generation;
		if (generation == ((file_index >> k_saved_game_index_generation_shift) & k_saved_game_index_generation_mask))
		{
			if (SAVED_GAME_INDEX_IS_BUILTIN(file_index))
				result = saved_game_pack_file_index(generation, (short)(file_index >> k_saved_game_index_slot_shift),
					true, file_index);
			else
				result = file_index;
		}
	}
	return result;
}

// Only the shared memory stage has a file cache.
// @retail 0x2157e0
void __stdcall saved_game_memory_initialize(long stage)
{
	switch (stage)
	{
	case _game_memory_stage_shared:
		{
			c_physical_memory_source source;
			source.unknown04 = k_physical_memory_source_default;
			saved_game_cache_allocate(&source);
		}
		break;
	}
	g_saved_game_storage_globals.is_memory_active = true;
}

// Save the directory details of signed-in disk profiles. Built-ins have only a file index.
// The memory source's release does nothing here. The cache pages return when the memory stage ends.
// @retail 0x215810
void saved_game_memory_dispose(void)
{
	void *cache = g_saved_game_storage_cache;

	if (cache)
	{
		long i;
		long count = g_saved_game_storage_globals.table.count;
		for (i = 0; i < count; i++)
		{
			s_saved_game_cached_profile *entry = &g_saved_game_storage_globals.table.entries[i];
			long file_index = (long)entry->file_index;
			saved_game_file_get_location(file_index, entry->location);
		}
		g_saved_game_storage_globals.has_retained_locations = true;
	}

	c_physical_memory_source source;
	source.unknown04 = k_physical_memory_source_default;
	c_physical_memory_source *reference = &source;
	if (cache)
	{
		reference->release(cache);
		g_saved_game_storage_cache = NULL;
	}
	g_saved_game_storage_globals.is_memory_active = false;
}

// The cache looks up a stored file by device and slot, without checking its type or generation.
// Without the cache, the retained profile list requires an exact file index match.
// @retail 0x216800
bool saved_game_file_get_location(long file_index, void *location)
{
	bool result = false;
	void *files = g_saved_game_storage_cache;

	if (files)
	{
		if (!SAVED_GAME_INDEX_IS_BUILTIN(file_index))
		{
			long unit = SAVED_GAME_INDEX_UNIT(file_index);
			long index = SAVED_GAME_INDEX_SLOT(file_index);
			s_saved_game_location_table *table = &((s_saved_game_storage_cache *)files)->locations + unit;
			long count = table->count;
			long bounded_index = index < 0 ? 0 : index > count - 1 ? count - 1 : index;
			if (bounded_index == index)
			{
				*(s_saved_game_file_location *)location = table->entries[index];
				result = true;
			}
		}
	}
	else if (g_saved_game_storage_globals.has_retained_locations)
	{
		long count = g_saved_game_storage_globals.table.count;
		for (long i = 0; i < count; i++)
		{
			long cached_index = (long)g_saved_game_storage_globals.table.entries[i].file_index;
			if (cached_index != NONE && cached_index == file_index)
			{
				*(s_saved_game_file_location *)location =
					*(s_saved_game_file_location *)g_saved_game_storage_globals.table.entries[i].location;
				result = true;
				break;
			}
		}
	}
	return result;
}

// The thread that queues a rename takes the lock. While it is held, another thread can update
// only that file, which lets the copy worker commit the new location.
// Updating a retained location leaves the return value false.
// @retail 0x2168b0
bool saved_game_file_set_location(long file_index, s_saved_game_file_location *location)
{
	// The original compiler reads the index through its stack address.
	long const *index_reference = &file_index;
	bool result = false;
	dword thread = GetCurrentThreadId();
	if (g_saved_game_storage_globals.file_lock.free ||
		(g_saved_game_storage_globals.file_lock.file_index == *index_reference &&
		g_saved_game_storage_globals.file_lock.thread != thread))
	{
		void *files = g_saved_game_storage_cache;
		if (files)
		{
			long unit = SAVED_GAME_INDEX_UNIT(*index_reference);
			long index = SAVED_GAME_INDEX_SLOT(*index_reference);
			s_saved_game_location_table *table = &((s_saved_game_storage_cache *)files)->locations + unit;
			long count = table->count;
			long bounded_index = index < 0 ? 0 : index > count - 1 ? count - 1 : index;
			if (bounded_index == index)
			{
				table->entries[index] = *(s_saved_game_file_location const *)location;
				result = true;
			}
		}
		else if (g_saved_game_storage_globals.has_retained_locations)
		{
			long count = g_saved_game_storage_globals.table.count;
			for (long i = 0; i < count; i++)
			{
				long cached_index = (long)g_saved_game_storage_globals.table.entries[i].file_index;
				if (cached_index != NONE && cached_index == *index_reference)
				{
					*(s_saved_game_file_location *)g_saved_game_storage_globals.table.entries[i].location =
						*(s_saved_game_file_location const *)location;
					break;
				}
			}
		}
	}
	return result;
}
