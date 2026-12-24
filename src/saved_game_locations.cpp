// @flags /O2 /Gr
// The game keeps signed-in profiles accessible while the file cache is absent.
// When the cache returns, each profile needs a file index for the new generation.

#include "base_definitions.h"
#include "loop_allocator.h"
#include "saved_game_storage.h"
#include <xtl.h>
#include <string.h>

struct s_profile_location_bytes
{
	byte data[0x40];
};

struct s_profile_location_table
{
	long count;
	s_profile_location_bytes entries[0x1000];
};

void *g_saved_game_storage_cache;

void saved_game_cache_allocate(void *ref);
bool saved_game_file_get_location(long b, void *a);

bool memory_unit_get_drive_letter(long memory_unit, char *drive_letter);
void saved_game_forget_profile_index(long handle);

/* Bits 22 through 30 hold the cache generation. Bit 21 marks a built-in file.
   Bits 8 through 20 select the slot. The low byte holds the device above the four type bits.
   This builds an index for device zero. */
static inline long saved_game_pack_file_index(long generation, short index, bool flag, long type)
{
	long handle = ((generation & 0x1ff) << 14) | (index & 0x1fff);

	if (flag)
		handle |= 0x2000;
	return (handle << 8) | (type & 15);
}

// After cache disposal, built-in profiles keep their slot and disk profiles must match by type
// and directory. The old index leaves the retained list even if the search fails.
// Without retained locations, only indices from the current generation survive. Failure returns -1.
// @retail 0x2170e0
long saved_game_refresh_profile_index(long file_index)
{
	(void)&file_index;
	long result = NONE;
	if (g_saved_game_storage_globals.has_retained_locations)
	{
		s_saved_game_cached_profile *cached = NULL;
		for (long i = 0; i < g_saved_game_storage_globals.table.count; i++)
		{
			long index = (long)g_saved_game_storage_globals.table.entries[i].file_index;
			if (index != NONE && index == file_index)
			{
				cached = &g_saved_game_storage_globals.table.entries[i];
				break;
			}
		}
		long type = file_index & 15;
		if ((bool)(((dword)file_index >> 21) & 1))
		{
			result = saved_game_pack_file_index(saved_game_storage_get_cache()->generation, (short)(file_index >> 8), true, type);
		}
		else
		{
			char drive;
			if (g_saved_game_storage_cache && memory_unit_get_drive_letter(0, &drive))
			{
				s_saved_game_location_iterator iterator;
				iterator.table = &saved_game_storage_get_cache()->locations;
				iterator.index = 0;
				s_saved_game_file_location location;
				location.name[0] = 0;
				location.display_name[0] = 0;
				while (saved_game_location_iterator_get(&iterator, &location))
				{
					long current = iterator.index++;

					if (location.type != type)
						continue;
					if (strncmp((char const *)cached->location, location.name, 20))
						continue;
					result = saved_game_pack_file_index(saved_game_storage_get_cache()->generation, (short)current, false, type);
					break;
				}
			}
		}
		saved_game_forget_profile_index(file_index);
		if (result != NONE)
		{
			g_saved_game_storage_globals.table.count++;
			g_saved_game_storage_globals.table.entries[g_saved_game_storage_globals.table.count - 1].file_index = (void *)result;
		}
	}
	else
	{
		long generation = saved_game_storage_get_cache()->generation;
		if (generation == ((file_index >> 22) & 0x1ff))
		{
			if ((bool)(((dword)file_index >> 21) & 1))
				result = saved_game_pack_file_index(generation, (short)(file_index >> 8), true, file_index);
			else
				result = file_index;
		}
	}
	return result;
}

// Marks saved game memory active and allocates the file cache for the first memory stage.
// @retail 0x2157e0
void __stdcall saved_game_memory_initialize(long stage)
{
	switch (stage)
	{
	case 1:
		{
			c_physical_memory_source ref;
			ref.unknown04 = 2;
			saved_game_cache_allocate(&ref);
		}
		break;
	}
	g_saved_game_storage_globals.is_memory_active = 1;
}

// Preserves the locations of signed-in profiles before releasing the file cache and marking memory inactive.
// @retail 0x215810
void saved_game_memory_dispose(void)
{
	void *table = g_saved_game_storage_cache;

	if (table)
	{
		long i;
		long count = g_saved_game_storage_globals.table.count;
		for (i = 0; i < count; i++)
		{
			s_saved_game_cached_profile *entry = &g_saved_game_storage_globals.table.entries[i];
			long file_index = (long)entry->file_index;
			saved_game_file_get_location(file_index, entry->location);
		}
		g_saved_game_storage_globals.has_retained_locations = 1;
	}

	c_physical_memory_source ref;
	ref.unknown04 = 2;
	c_physical_memory_source *reference = &ref;
	if (table)
	{
		reference->release(table);
		g_saved_game_storage_cache = 0;
	}
	g_saved_game_storage_globals.is_memory_active = 0;
}

// The cache supplies locations only for files on disk. Without it, the lookup uses the retained
// profile list and requires an exact file index match.
// @retail 0x216800
bool saved_game_file_get_location(long file_index, void *location)
{
	bool result = false;
	void *files = g_saved_game_storage_cache;

	if (files)
	{
		if (!((bool)(((dword)file_index >> 21) & 1)))
		{
			long unit = (file_index >> 4) & 0xf;
			long index = (file_index >> 8) & 0x1fff;
			s_profile_location_table *table = (s_profile_location_table *)((byte *)files + 0xbef8) + unit;
			long count = table->count;
			long bounded_index = index < 0 ? 0 : index > count - 1 ? count - 1 : index;
			if (bounded_index == index)
			{
				*(s_profile_location_bytes *)location = table->entries[index];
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
				*(s_profile_location_bytes *)location = *(s_profile_location_bytes *)g_saved_game_storage_globals.table.entries[i].location;
				result = true;
				break;
			}
		}
	}
	return result;
}

struct s_saved_game_file_location;

// While a file is locked, only a different thread can update its location, and other files are blocked.
// Updating a retained location leaves the return value false.
// @retail 0x2168b0
bool saved_game_file_set_location(long file_index, s_saved_game_file_location *location)
{
	long const *index_reference = &file_index;
	bool result = false;
	dword thread = GetCurrentThreadId();
	if (g_saved_game_storage_globals.file_lock.free || (g_saved_game_storage_globals.file_lock.file_index == *index_reference && g_saved_game_storage_globals.file_lock.thread != thread))
	{
		void *files = g_saved_game_storage_cache;
		if (files)
		{
			long unit = (*index_reference >> 4) & 0xf;
			long index = (*index_reference >> 8) & 0x1fff;
			s_profile_location_table *table = (s_profile_location_table *)((byte *)files + 0xbef8) + unit;
			long count = table->count;
			long bounded_index = index < 0 ? 0 : index > count - 1 ? count - 1 : index;
			if (bounded_index == index)
			{
				table->entries[index] = *(s_profile_location_bytes const *)location;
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
					*(s_profile_location_bytes *)g_saved_game_storage_globals.table.entries[i].location = *(s_profile_location_bytes const *)location;
					break;
				}
			}
		}
	}
	return result;
}

