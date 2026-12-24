// @flags /O2 /Gr
/* The six cache files on the hard disk that maps are copied to: slot 0 holds the shared map, 1 the campaign
   shared map, 2 the main menu, 3 a multiplayer map, and 4 and 5 campaign maps. Their paths, sizes and
   headers, and the choice of the slot for a new copy. */

#include "base_definitions.h"
#include <string.h>
#include "async.h"
#include "map_tags_and_load_progress.h"

struct s_cache_file
{
	void *handle;
	byte header[0x800];
};

#include <stddef.h>
#include "cache_file_table.h"

// Returns the slot of a map that other maps depend on, or NONE: type 0 is the main menu, 1 the shared map and
// 2 the campaign shared map. These are not the types of cache_file_choose_slot.
// @retail 0x214c70
long cache_file_slot_from_type(long type)
{
	long result = NONE;

	switch (type)
	{
	case 0:
		result = 2;
		break;
	case 1:
		result = 0;
		break;
	case 2:
		result = 1;
		break;
	}
	return result;
}

// Returns the cache file of a map that other maps depend on, or NULL. The types are those of the function
// above.
// @retail 0x214c30
s_cache_file *cache_file_from_type(long type)
{
	s_cache_file *result = NULL;
	long slot = cache_file_slot_from_type(type);

	if (slot != NONE)
	{
		result = &g_cache_file_table.files[slot];
	}
	return result;
}

/* The slot range includes both endpoints. The size limit is in bytes. */
struct s_cache_file_limits
{
	long first;
	long last;
	long size;
};

const s_cache_file_limits g_cache_file_limits_table[5] =
{
	{2, 2, 0x5000000},
	{0, 0, 0xb400000},
	{1, 1, 0x20800000},
	{3, 3, 0x5000000},
	{4, 5, 0x11800000}
};

static __forceinline s_cache_file_limits const *cache_file_limits_find(long index)
{
	s_cache_file_limits const *result = NULL;
	dword i;

	for (i = 0; i < 5; i++)
	{
		s_cache_file_limits const *limits = &g_cache_file_limits_table[i];

		if (index >= limits->first && index <= limits->last)
		{
			result = limits;
			break;
		}
	}
	return result;
}

// Returns the slot capacity in bytes, or zero for an unknown slot.
__forceinline long cache_file_size_limit(long index)
{
	long result = 0;
	s_cache_file_limits const *limits = cache_file_limits_find(index);

	if (limits)
	{
		result = limits->size;
	}
	return result;
}

// The same as cache_file_size_limit, but not inlined, to match the original's code.
__declspec(noinline) long cache_file_size_limit_out_of_line(long index);

// @retail 0x214c90
long cache_file_size_limit_out_of_line(long index)
{
	return cache_file_size_limit(index);
}

char const *g_map_slot_suffix = ".map";

char *string_format_bounded(char *buffer, long maximum_count, char const *format, ...);

// Writes the path of the file of a slot. Slots 0 and 1 are on drive z, the others on drive n.
// @retail 0x214cc0
void cache_file_path_from_slot(long index, char *path, long path_size)
{
	s_cache_file_limits const *limits = cache_file_limits_find(index);

	strncpy(path, "", path_size);
	path[path_size - 1] = 0;
	if (limits)
	{
		char const *drive = NULL;

		if (index >= 0 && index <= 1)
		{
			drive = "z:\\";
		}
		else if (index >= 2 && index <= 5)
		{
			drive = "n:\\";
		}
		string_format_bounded(path, path_size, "%scache%03d%s", drive, index, g_map_slot_suffix);
	}
}

bool cache_header_verify(s_cache_header const *header);

__forceinline s_cache_header *cache_file_get_header(s_cache_file *file)
{
	return (s_cache_header *)file->header;
}

// Reads the map header of a slot's file and waits for it. Returns false if the header is not valid.
// @retail 0x2149c0
bool cache_file_header_read(long index)
{
	s_cache_file *file = &g_cache_file_table.files[index];
	bool volatile done = false;
	dword volatile bytes_read = 0;
	bool volatile result = false;
	char path[256];

	cache_file_path_from_slot(index, path, sizeof(path));
	s_cache_header *header = cache_file_get_header(file);
	async_read_queue_task(*(s_file_handle *)&file->handle, header, 0x800, 0, 0, 6, (dword *)&bytes_read, &done);
	/* The repeated completion test matches the original code. */
	if (!done)
	{
		while (!done)
		{
			SwitchToThread();
		}
	}
	if (bytes_read == 0x800 && cache_header_verify(header))
	{
		return true;
	}
	return result;
}

/* the time when the map in a file was last used */
__forceinline FILETIME const *cache_file_time(s_cache_file const *file)
{
	return (FILETIME const *)((byte const *)file + 0x150);
}

__forceinline FILETIME cache_file_current_time(void)
{
	FILETIME result;
	GetSystemTimeAsFileTime(&result);
	return result;
}

__declspec(noinline) bool cache_file_slot_precedes(long first_index, long second_index);

// Prefers the second slot for replacement if it has an older timestamp, a higher size limit or a future
// timestamp. A future timestamp on the first slot overrides all three tests. A first index of NONE
// always returns true, even when both indices are NONE.
// @retail 0x214ac0
bool cache_file_slot_precedes(long first_index, long second_index)
{
	bool result = false;
	FILETIME now = cache_file_current_time();

	if (first_index == NONE)
	{
		result = true;
		goto done;
	}
	if (second_index == NONE)
	{
		result = false;
		goto done;
	}
	s_cache_file const *first = &g_cache_file_table.files[first_index];
	s_cache_file const *second = &g_cache_file_table.files[second_index];

	if (CompareFileTime(cache_file_time(first), &now) > 0)
	{
		goto done;
	}
	if (CompareFileTime(cache_file_time(second), &now) <= 0 &&
		(dword)cache_file_size_limit_out_of_line(first_index) >= (dword)cache_file_size_limit_out_of_line(second_index) &&
		CompareFileTime(cache_file_time(second), cache_file_time(first)) >= 0)
	{
		goto done;
	}
	result = true;
done:
	return result;
}

// Chooses the slot that a new map is copied to, or NONE. Slots go by the type of the map: 0 campaign, 1
// multiplayer, 2 main menu, 3 shared and 4 campaign shared. The file that the game reads now and files that
// are too small are left out.
// @retail 0x214b80
long cache_file_choose_slot(short type, dword size)
{
	long result = NONE;
	long first;
	long last;

	switch (type)
	{
	case 3:
		first = 0;
		last = 0;
		break;
	case 4:
		first = 1;
		last = 1;
		break;
	case 1:
		first = 3;
		last = 3;
		break;
	case 0:
		first = 4;
		last = 5;
		break;
	case 2:
		first = 2;
		last = 2;
		break;
	default:
		__assume(0);
	}
	for (long index = first; index <= last; index++)
	{
		if (g_cache_file_table.current != index && (dword)cache_file_size_limit(index) >= size && cache_file_slot_precedes(result, index))
		{
			result = index;
		}
	}
	return result;
}
