// @flags /O2 /Gr
// Looks up and updates save locations by file index and manages the cache that holds them.
// Start at saved_game_file_get_location for a save's directory, display name, type and language.
// To follow a signed-in profile across a cache change, start at saved_game_memory_dispose.
// It keeps the location in a separate list while the cache is absent. When the cache returns,
// saved_game_refresh_profile_index finds the index for its new generation, the number that identifies the cache.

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

void *g_saved_game_storage_cache;

// Packs a file index for a slot on the hard disk or among the built-in files. The device bits stay zero, which
// is the hard disk.
static inline long saved_game_pack_file_index(long generation, short slot, bool is_builtin, long type)
{
	long packed_index =
		((generation & k_saved_game_index_generation_mask) <<
			(k_saved_game_index_generation_shift - k_saved_game_index_slot_shift)) |
		(slot & k_saved_game_index_slot_mask);

	if (is_builtin)
		packed_index |= 1 << (k_saved_game_index_builtin_bit - k_saved_game_index_slot_shift);
	return (packed_index << k_saved_game_index_slot_shift) | SAVED_GAME_INDEX_TYPE(type);
}

// Returns the current file index of a signed-in profile, or NONE if it cannot recover the index.
// With retained locations it replaces the old index on success and drops it on a miss.
// Without retained locations the old index must belong to the current cache generation.
// @retail 0x2170e0
long saved_game_refresh_profile_index(long file_index)
{
	// Taking the address keeps the file index on the stack.
	(void)&file_index;
	long result = NONE;
	if (g_saved_game_storage_globals.has_retained_locations)
	{
		// A disk profile must have a retained entry. The directory comparison below assumes we found it.
		s_saved_game_cached_profile *retained = NULL;
		for (long i = 0; i < g_saved_game_storage_globals.signed_in_profiles.count; i++)
		{
			long retained_index = (long)g_saved_game_storage_globals.signed_in_profiles.entries[i].file_index;
			if (retained_index != NONE && retained_index == file_index)
			{
				retained = &g_saved_game_storage_globals.signed_in_profiles.entries[i];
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
				location.directory[0] = 0;
				location.display_name[0] = 0;
				while (saved_game_location_iterator_get(&iterator, &location))
				{
					long slot = iterator.index++;

					if (location.type != type)
						continue;
					if (strncmp(retained->location.directory, location.directory, sizeof(location.directory)))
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
			g_saved_game_storage_globals.signed_in_profiles.count++;
			g_saved_game_storage_globals.signed_in_profiles.entries
				[g_saved_game_storage_globals.signed_in_profiles.count - 1].file_index = (void *)result;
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

// Marks saved game memory active and, at the shared stage, allocates the file cache. That stage serves the menus,
// multiplayer and distributed campaigns (game_memory_stage_callbacks.h).
// @retail 0x2157e0
void __stdcall saved_game_memory_initialize(long stage)
{
	switch (stage)
	{
	case _game_memory_stage_shared:
		{
			c_physical_memory_source source;
			source.unused_value = k_physical_memory_source_default; // The repeated store matches the original's code.
			saved_game_cache_allocate(&source);
		}
		break;
	}
	g_saved_game_storage_globals.is_memory_active = true;
}

// Retains signed-in profile locations before dropping the file cache and marking saved game memory inactive.
// Built-ins have only a file index. The cache pages return when the memory stage ends.
// @retail 0x215810
void saved_game_memory_dispose(void)
{
	void *cache = g_saved_game_storage_cache;

	if (cache)
	{
		long i;
		long count = g_saved_game_storage_globals.signed_in_profiles.count;
		for (i = 0; i < count; i++)
		{
			s_saved_game_cached_profile *entry = &g_saved_game_storage_globals.signed_in_profiles.entries[i];
			long file_index = (long)entry->file_index;
			saved_game_file_get_location(file_index, &entry->location);
		}
		g_saved_game_storage_globals.has_retained_locations = true;
	}

	c_physical_memory_source source;
	source.unused_value = k_physical_memory_source_default; // The repeated store matches the original's code.
	// The release goes through a pointer to match the original's code. It does nothing for this source.
	c_physical_memory_source *reference = &source;
	if (cache)
	{
		reference->release(cache);
		g_saved_game_storage_cache = NULL;
	}
	g_saved_game_storage_globals.is_memory_active = false;
}

// Copies the location of a file and returns true, or returns false if it is unknown.
// The cache looks up a stored file by device and slot, without checking its type or generation.
// It has a table only for device 0, the hard disk. The step to the table of another device is not checked.
// Without the cache, an exact retained index can succeed even for a built-in with no saved location.
// The copy is then whatever the list entry last held.
// @retail 0x216800
bool saved_game_file_get_location(long file_index, s_saved_game_file_location *location)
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
			// The slot is in range if limiting it to the list leaves it unchanged.
			long bounded_index = index < 0 ? 0 : index > count - 1 ? count - 1 : index;
			if (bounded_index == index)
			{
				*location = table->entries[index];
				result = true;
			}
		}
	}
	else if (g_saved_game_storage_globals.has_retained_locations)
	{
		long count = g_saved_game_storage_globals.signed_in_profiles.count;
		for (long i = 0; i < count; i++)
		{
			long retained_index = (long)g_saved_game_storage_globals.signed_in_profiles.entries[i].file_index;
			if (retained_index != NONE && retained_index == file_index)
			{
				*location = g_saved_game_storage_globals.signed_in_profiles.entries[i].location;
				result = true;
				break;
			}
		}
	}
	return result;
}

// Updates a file's location and returns true only if it updates the active cache.
// Without a cache it can update a retained profile location and still return false.
// While a rename holds the lock, only a thread other than the one that took the lock can update the locked file.
// That is the worker, which copies the save. Other files are blocked.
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
				table->entries[index] = *location;
				result = true;
			}
		}
		else if (g_saved_game_storage_globals.has_retained_locations)
		{
			long count = g_saved_game_storage_globals.signed_in_profiles.count;
			for (long i = 0; i < count; i++)
			{
				long retained_index = (long)g_saved_game_storage_globals.signed_in_profiles.entries[i].file_index;
				if (retained_index != NONE && retained_index == *index_reference)
				{
					g_saved_game_storage_globals.signed_in_profiles.entries[i].location = *location;
					break;
				}
			}
		}
	}
	return result;
}
