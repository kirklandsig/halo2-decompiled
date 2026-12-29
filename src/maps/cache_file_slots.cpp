// @flags /O2 /Gr
/* Manages the paths, sizes and headers of the six files that hold copies of maps on the hard disk.
   Start at cache_file_choose_slot to see where a new copy goes and cache_file_header_read to see how
   the game checks a map already in a slot. */

#include "base_definitions.h"
#include "files.h"
#include <string.h>
#include "async.h"
#include "map_tags_and_load_progress.h"
#include "string_format.h"

#include <stddef.h>
#include "cache_copy_globals.h"
#include "cache_file_record.h"
#include "cache_file_slots.h"
#include "cache_file_size_limits.h"

// Returns the slot of an e_map_dependency, or NONE.
// @retail 0x214c70
long cache_file_slot_from_type(long dependency)
{
	long result = NONE;

	switch (dependency)
	{
	case _map_dependency_main_menu:
		result = _cache_file_slot_main_menu;
		break;
	case _map_dependency_shared:
		result = _cache_file_slot_shared;
		break;
	case _map_dependency_campaign_shared:
		result = _cache_file_slot_campaign_shared;
		break;
	}
	return result;
}

// Returns the cache file of an e_map_dependency, or NULL.
// @retail 0x214c30
s_cache_file *cache_file_from_type(long dependency)
{
	s_cache_file *result = NULL;
	long slot = cache_file_slot_from_type(dependency);

	if (slot != NONE)
	{
		result = &g_cache_file_table.files[slot];
	}
	return result;
}

// The slots for one kind of map, and the largest map that fits in each. The table is searched by slot, since its
// rows do not follow the order of e_map_type.
struct s_cache_file_limits
{
	long first_slot;
	long last_slot;
	long maximum_bytes;
};

const s_cache_file_limits g_cache_file_limits_table[k_map_type_count] =
{
	{_cache_file_slot_main_menu, _cache_file_slot_main_menu, k_maximum_main_menu_map_size},
	{_cache_file_slot_shared, _cache_file_slot_shared, k_maximum_shared_map_size},
	{_cache_file_slot_campaign_shared, _cache_file_slot_campaign_shared, k_maximum_campaign_shared_map_size},
	{_cache_file_slot_multiplayer, _cache_file_slot_multiplayer, k_maximum_multiplayer_map_size},
	{_cache_file_slot_campaign_0, _cache_file_slot_campaign_1, k_maximum_campaign_map_size}
};

// Returns the row whose range includes this slot, or NULL.
static __forceinline s_cache_file_limits const *cache_file_limits_find(long slot_index)
{
	s_cache_file_limits const *result = NULL;
	dword i;

	for (i = 0; i < k_map_type_count; i++)
	{
		s_cache_file_limits const *limits = &g_cache_file_limits_table[i];

		if (slot_index >= limits->first_slot && slot_index <= limits->last_slot)
		{
			result = limits;
			break;
		}
	}
	return result;
}

// Returns the slot capacity in bytes, or zero for an unknown slot.
__forceinline long cache_file_size_limit(long slot_index)
{
	long result = 0;
	s_cache_file_limits const *limits = cache_file_limits_find(slot_index);

	if (limits)
	{
		result = limits->maximum_bytes;
	}
	return result;
}

// Returns the slot capacity in bytes, or zero for an unknown slot.
// Calls cache_file_size_limit without inlining this wrapper to match the original's code.
__declspec(noinline) long cache_file_size_limit_out_of_line(long slot_index);

// @retail 0x214c90
long cache_file_size_limit_out_of_line(long slot_index)
{
	return cache_file_size_limit(slot_index);
}

char const *g_map_slot_suffix = ".map";

// Writes the path of the file of a slot. The shared maps are on drive z, the others on drive n.
// @retail 0x214cc0
void cache_file_path_from_slot(long slot_index, char *path, long path_size)
{
	s_cache_file_limits const *limits = cache_file_limits_find(slot_index);

	strncpy(path, "", path_size);
	path[path_size - 1] = 0;
	if (limits)
	{
		char const *drive = NULL;

		if (slot_index >= _cache_file_slot_shared && slot_index <= _cache_file_slot_campaign_shared)
		{
			drive = "z:\\";
		}
		else if (slot_index >= _cache_file_slot_main_menu && slot_index <= _cache_file_slot_campaign_1)
		{
			drive = "n:\\";
		}
		string_format_bounded(path, path_size, "%scache%03d%s", drive, slot_index, g_map_slot_suffix);
	}
}

// Returns the slot's header buffer as the record that cache_header_verify checks.
__forceinline s_cache_header *cache_file_get_header(s_cache_file *file)
{
	return (s_cache_header *)file->header;
}

// Waits for the slot's header read and returns true only if the whole header arrives and passes cache_header_verify.
// @retail 0x2149c0
bool cache_file_header_read(long slot_index)
{
	s_cache_file *file = &g_cache_file_table.files[slot_index];
	// The asynchronous reader updates the byte count and completion flag.
	bool volatile done = false;
	dword volatile bytes_read = 0;
	// The failure result has its own stack slot to match the original's code.
	bool volatile failure_result = false;
	char path[k_file_path_capacity];

	// The path is still built here even though the read uses the open handle.
	cache_file_path_from_slot(slot_index, path, sizeof(path));
	s_cache_header *header = cache_file_get_header(file);
	// The queue takes the open handle by value in a one-field record.
	async_read_queue_task(*(s_file_handle *)&file->handle, header, sizeof(*header), 0,
		_async_category_map_slots, k_async_priority_waited_for, (dword *)&bytes_read, &done);
	/* The repeated completion test matches the original code. */
	if (!done)
	{
		while (!done)
		{
			SwitchToThread();
		}
	}
	if (bytes_read == sizeof(*header) && cache_header_verify(header))
	{
		return true;
	}
	return failure_result;
}

/* Returns a pointer to the copy time in the slot's map header. */
__forceinline FILETIME const *cache_file_time(s_cache_file const *file)
{
	return &((s_copy_header_view const *)file->header)->copy_time;
}

__forceinline FILETIME cache_file_current_time(void)
{
	FILETIME result;
	GetSystemTimeAsFileTime(&result);
	return result;
}

// Returns true if the search should replace current_best with candidate as the slot to overwrite.
// The slot search calls the replacement test separately to match the original's code.
__declspec(noinline) bool cache_file_slot_is_worse_than(long current_best, long candidate);

// Tells whether the candidate is a better slot to overwrite than the best one so far. It is if its map was copied
// earlier, if its size limit is higher or if its timestamp lies in the future. A best slot whose own timestamp
// lies in the future stays the best, whatever the three tests say. Without a best slot (NONE) the result is always
// true, even for a candidate of NONE.
// @retail 0x214ac0
bool cache_file_slot_is_worse_than(long current_best, long candidate)
{
	bool result = false;
	FILETIME now = cache_file_current_time();

	if (current_best == NONE)
	{
		result = true;
		goto done;
	}
	if (candidate == NONE)
	{
		result = false;
		goto done;
	}
	s_cache_file const *best_file = &g_cache_file_table.files[current_best];
	s_cache_file const *candidate_file = &g_cache_file_table.files[candidate];

	if (CompareFileTime(cache_file_time(best_file), &now) > 0)
	{
		goto done;
	}
	if (CompareFileTime(cache_file_time(candidate_file), &now) <= 0 &&
		(dword)cache_file_size_limit_out_of_line(current_best) >= (dword)cache_file_size_limit_out_of_line(candidate) &&
		CompareFileTime(cache_file_time(candidate_file), cache_file_time(best_file)) >= 0)
	{
		goto done;
	}
	result = true;
done:
	return result;
}

// Chooses the slot that a new map of an e_map_type is copied to, or NONE. The file that the game reads now and
// files that are too small are left out. A closed slot can still be chosen.
// @retail 0x214b80
long cache_file_choose_slot(short map_type, dword map_size)
{
	long result = NONE;
	long first_slot;
	long last_slot;

	switch (map_type)
	{
	case _map_type_shared:
		first_slot = _cache_file_slot_shared;
		last_slot = _cache_file_slot_shared;
		break;
	case _map_type_campaign_shared:
		first_slot = _cache_file_slot_campaign_shared;
		last_slot = _cache_file_slot_campaign_shared;
		break;
	case _map_type_multiplayer:
		first_slot = _cache_file_slot_multiplayer;
		last_slot = _cache_file_slot_multiplayer;
		break;
	case _map_type_campaign:
		first_slot = _cache_file_slot_campaign_0;
		last_slot = _cache_file_slot_campaign_1;
		break;
	case _map_type_main_menu:
		first_slot = _cache_file_slot_main_menu;
		last_slot = _cache_file_slot_main_menu;
		break;
	default:
		__assume(0);
	}
	for (long index = first_slot; index <= last_slot; index++)
	{
		if (g_cache_file_table.current != index && (dword)cache_file_size_limit(index) >= map_size &&
			cache_file_slot_is_worse_than(result, index))
		{
			result = index;
		}
	}
	return result;
}
