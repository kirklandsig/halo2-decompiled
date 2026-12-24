// @flags /O2 /Gr
/* Requests to copy maps from the disc to the cache files on the hard disk: which file a map name stands for,
   whether it is in the cache, being copied or waiting, and how often its copy has failed. The copy itself is
   in cache_copy_state_machine.cpp. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "map_file_path.h"
#include "cache_copy_globals.h"

char *csprintf_256(char *buffer, const char *format, ...);
int string_compare_ignore_case(char const *s1, char const *s2);

/* an open cache file: its handle and the header of the map in it, with the path of the map at +0x24 */
struct s_cache_file
{
	HANDLE handle;
	byte unknown04[0x800];
};

#include "cache_file_table.h"

#define cache_file_map_name(index) ((char const *)&g_cache_file_table.files[index] + 0x24)

/* Where a map is. _map_location_open means it is in a cache file. Despite its name,
   _map_location_copied means that the copy of the map has failed three times and is not tried again. */
enum
{
	_map_location_none = 0,
	_map_location_queued,
	_map_location_copying,
	_map_location_open,
	_map_location_copied
};

__declspec(noinline) void cache_copy_hurry(void);

// Copies a path in lower case and without its extension, which starts at the first dot after any leading
// dots. name holds 256 characters.
// @retail 0x214d40
void map_name_from_path(char const *path, char *name)
{
	char *extension;
	char *c;
	dword count;

	strncpy(name, path, 0x100);
	name[0xff] = 0;
	extension = name + strspn(name, ".");
	if (*extension)
	{
		extension = strpbrk(extension, ".");
		if (extension)
		{
			*extension = 0;
		}
	}
	for (count = 0x100, c = name; *c && count-- > 0; c++)
	{
		char character = *c;

		if (character >= 'A' && character <= 'Z')
		{
			character += 'a' - 'A';
		}
		*c = character;
	}
}

// Only absolute paths starting with a lowercase t or w drive letter keep their folders. Other names
// use the last backslash-separated component in the disc's maps folder.
// @retail 0x214db0
void s_map_name::map_file_path_get(char *path) const
{
	char name[256];

	if (text[0] == 't' && text[1] == ':' && text[2] == '\\' ||
		text[0] == 'w' && text[1] == ':' && text[2] == '\\')
	{
		map_name_from_path(text, name);
		csprintf_256(path, "%s.map", name);
	}
	else
	{
		char const *file_name = strrchr(text, '\\');

		if (file_name)
		{
			file_name++;
		}
		else
		{
			file_name = text;
		}
		map_name_from_path(file_name, name);
		csprintf_256(path, "d:\\maps\\%s.map", name);
	}
}

// Returns the slot of the cache file that holds a map, or NONE.
// @retail 0x214a60
long cache_file_find(char const *map_name)
{
	char path[256];
	long result = NONE;
	long index;

	path[0] = 0;
	((s_map_name const *)map_name)->map_file_path_get(path);
	for (index = 0; index < MAXIMUM_CACHE_FILES; index++)
	{
		if (!string_compare_ignore_case(path, cache_file_map_name(index)))
		{
			result = index;
			break;
		}
	}
	return result;
}

// Finds the record of the failed copies of a map, or NULL.
// @retail 0x214060
s_cache_copy *cache_copy_find(char const *map_name)
{
	s_cache_copy *result;
	char path[256];
	dword index;

	path[0] = 0;
	result = NULL;
	((s_map_name const *)map_name)->map_file_path_get(path);
	for (index = 0; index < MAXIMUM_CACHE_COPIES; index++)
	{
		s_cache_copy *copy = &g_cache_file_table.copies[index];

		if (!strcmp(path, copy->path))
		{
			result = copy;
			break;
		}
	}
	return result;
}

// Clears the count of failed copies of a map, once it has been copied.
// @retail 0x2141b0
void cache_copy_forget(char const *map_name)
{
	s_cache_copy *copy = cache_copy_find(map_name);

	if (copy)
	{
		memset(copy, 0, sizeof(*copy));
	}
}

// Counts a failed copy of a map. A map without a record takes a free one, or the one that was used longest
// ago. The result of the last call is not used, as in the original.
// @retail 0x214100
void __stdcall cache_copy_record_use(char const *map_name)
{
	s_map_file_path path;
	s_cache_copy *copy;

	path.text[0] = 0;
	path.get(map_name);
	copy = cache_copy_find(path.text);
	if (!copy)
	{
		dword index;

		for (index = 0; index < MAXIMUM_CACHE_COPIES; index++)
		{
			s_cache_copy *candidate = &g_cache_file_table.copies[index];

			if (!candidate->path[0])
			{
				copy = candidate;
				break;
			}
			if (!copy || candidate->last_used < copy->last_used)
			{
				copy = candidate;
			}
		}
		if (copy)
		{
			memcpy(copy->path, path.text, sizeof(path.text));
			copy->state = 0;
		}
	}
	if (copy)
	{
		copy->last_used = GetTickCount();
		copy->state++;
		cache_copy_find(map_name);
	}
}

// Tells whether the copy of a map has failed three times, so that it is not tried again.
// @retail 0x2141d0
bool cache_copy_complete(char const *map_name)
{
	s_cache_copy *copy = cache_copy_find(map_name);
	long state = 0;

	if (copy)
	{
		state = copy->state;
	}
	return state >= 3 ? true : false;
}

long texture_cache_borrow_memory_with_timeout(long type, long size, long user_data, long update, long release);
void texture_cache_take_back_block(long address);
bool cache_copy_advance(void);

// Gives the copy buffer back to the texture cache.
// @retail 0x214030
void cache_copy_buffer_release(void)
{
	if (g_cache_copy_globals.buffer)
	{
		texture_cache_take_back_block(g_cache_copy_globals.buffer);
		g_cache_copy_globals.buffer = 0;
		g_cache_copy_globals.buffer_size = 0;
	}
}

// Called when the texture cache wants its memory back. Runs the copy until the step that uses the buffer has
// ended and the buffer is released.
// @retail 0x213fa0
void __stdcall cache_copy_buffer_reclaim(long address, long user_data)
{
	while (g_cache_copy_globals.buffer)
	{
		g_cache_copy_globals.reclaim_requested = true;
		if (g_cache_copy_globals.done)
		{
			cache_copy_advance();
		}
	}
}

// Makes the copy buffer the given size in bytes, with memory from the texture cache. Leaves no buffer when no
// memory is free.
// @retail 0x213fe0
void cache_copy_buffer_resize(long size)
{
	if (g_cache_copy_globals.buffer_size != size)
	{
		cache_copy_buffer_release();
		g_cache_copy_globals.buffer = texture_cache_borrow_memory_with_timeout(0, size, 0, 0, (long)cache_copy_buffer_reclaim);
		if (g_cache_copy_globals.buffer)
		{
			g_cache_copy_globals.buffer_size = size;
		}
	}
}

// Returns the priority of the copy in progress if it is of this map, or else NONE.
// @retail 0x213e30
long cache_copy_current_priority(char const *map_name)
{
	long result = NONE;
	s_map_file_path path;
	s_map_file_path current_path;

	path.text[0] = 0;
	path.get(map_name);
	current_path.text[0] = 0;
	current_path.get(g_cache_copy_globals.path);
	if (!string_compare_ignore_case(path.text, current_path.text))
	{
		result = g_cache_copy_globals.requests[0].priority;
	}
	return result;
}

// Returns the priority of the waiting copy if it is of this map, or else NONE.
// @retail 0x213e90
long cache_copy_queued_priority(char const *map_name)
{
	long result = NONE;
	s_map_file_path path;
	s_map_file_path queued_path;

	path.text[0] = 0;
	path.get(map_name);
	queued_path.text[0] = 0;
	queued_path.get(g_cache_copy_globals.requests[1].map_name);
	if (!string_compare_ignore_case(path.text, queued_path.text))
	{
		result = g_cache_copy_globals.requests[1].priority;
	}
	return result;
}

/* not inlined into map_load_request_get, to match the original's code */
__declspec(noinline) long cache_copy_priority(char const *map_name);

// Returns the priority of the copy of a map, in progress or waiting, or NONE.
// @retail 0x213ef0
long cache_copy_priority(char const *map_name)
{
	long result = cache_copy_current_priority(map_name);

	if (result == NONE)
	{
		result = cache_copy_queued_priority(map_name);
	}
	return result;
}

// A cached map takes precedence over the failure count, then active and queued requests are checked.
// The final comparison yields 1 for _map_location_queued or 0 for _map_location_none.
// @retail 0x213f10
long map_location_get(char const *map_name)
{
	s_map_file_path path;
	s_cache_copy *copy;

	path.text[0] = 0;
	path.get(map_name);
	if (cache_file_find(path.text) != NONE)
	{
		return _map_location_open;
	}
	copy = cache_copy_find(map_name);
	if (copy && copy->state >= 3)
	{
		return _map_location_copied;
	}
	if (cache_copy_current_priority(map_name) != NONE)
	{
		return _map_location_copying;
	}
	return cache_copy_queued_priority(map_name) != NONE;
}

// Tells whether two map names stand for the same file.
// @retail 0x214e40
bool map_names_equal(char const *map_name, char const *other_map_name)
{
	bool result = false;
	s_map_file_path path;
	s_map_file_path other_path;

	path.text[0] = 0;
	other_path.text[0] = 0;
	path.get(map_name);
	other_path.get(other_map_name);
	if (!strcmp(path.text, other_path.text))
	{
		result = true;
	}
	return result;
}

// Stops the copy in progress, so that the waiting one can start: goes on with the steps that close it (0x11),
// with the result 2.
// @retail 0x214990
void cache_copy_hurry(void)
{
	if (g_cache_copy_globals.state && g_cache_copy_globals.state < 0x11)
	{
		g_cache_copy_globals.result = 2;
		g_cache_copy_globals.state = 0x11;
	}
}

// Accepts cached maps and updates the priority of existing requests. A new request loses to a higher
// priority waiting request or fails after three recorded failures. A waiting request with at least the
// current priority stops the active copy before cleanup.
// @retail 0x213d20
bool map_copy_request(char const *map_name, long priority)
{
	bool result = false;
	long location = map_location_get(map_name);
	char path[256];

	path[0] = 0;
	((s_map_name const *)map_name)->map_file_path_get(path);
	if (location == _map_location_none)
	{
		if (!g_cache_copy_globals.requests[1].map_name[0] || priority >= g_cache_copy_globals.requests[1].priority)
		{
			memset(&g_cache_copy_globals.requests[1], 0, sizeof(g_cache_copy_globals.requests[1]));
			strncpy(g_cache_copy_globals.requests[1].map_name, path, 0x100);
			g_cache_copy_globals.requests[1].map_name[0xff] = 0;
			g_cache_copy_globals.requests[1].priority = priority;
			result = true;
		}
	}
	else if (location == _map_location_copying)
	{
		if (map_names_equal(path, g_cache_copy_globals.requests[0].map_name))
		{
			g_cache_copy_globals.requests[0].priority = priority;
		}
		result = true;
	}
	else if (location == _map_location_queued)
	{
		if (map_names_equal(path, g_cache_copy_globals.requests[1].map_name))
		{
			g_cache_copy_globals.requests[1].priority = priority;
		}
		result = true;
	}
	else if (location == _map_location_open)
	{
		result = true;
	}
	if (g_cache_copy_globals.requests[0].map_name[0] && g_cache_copy_globals.requests[1].map_name[0] && g_cache_copy_globals.requests[1].priority >= g_cache_copy_globals.requests[0].priority)
	{
		cache_copy_hurry();
	}
	return result;
}
