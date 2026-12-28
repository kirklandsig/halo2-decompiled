// @flags /O2 /Gr
/* Handles requests to copy maps from the disc to the hard disk cache. Resolves map names, tracks requests
   and failures, and borrows the copy buffer from the texture cache. Start at map_copy_request, at the end.
   The copy itself is in cache_copy_state_machine.cpp. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "map_file_path.h"
#include "cache_copy_globals.h"
#include "http_connection.h"
#include "string_compare_ignore_case.h"
#include "texture_cache_bitmaps.h"
#include "cache_copy_state_machine.h"
#include "cache_copy_requests.h"
#include <stddef.h>
#include "cache_file_record.h"

/* Gets the map file path from a cache slot's header. The path is empty for an unused slot.
   The loader stores the header as bytes. The copy worker needs its own typed layout to match
   the original code. */
#define cache_file_map_path(index) (((s_copy_header_view const *)g_cache_file_table.files[index].header)->map_file_path)

// Stops the active copy by sending it to cleanup.
// map_copy_request calls cache_copy_abort out of line to match the original's code.
__declspec(noinline) void cache_copy_abort(void);

// Copies a path in lower case and without its extension, which starts at the first dot after any leading
// dots. name holds k_cache_map_path_capacity characters.
// @retail 0x214d40
void map_name_from_path(char const *path, char *name)
{
	char *extension;
	char *cursor;
	dword count;

	strncpy(name, path, k_cache_map_path_capacity);
	name[k_cache_map_path_capacity - 1] = 0;
	extension = name + strspn(name, ".");
	if (*extension)
	{
		extension = strpbrk(extension, ".");
		if (extension)
		{
			*extension = 0;
		}
	}
	for (count = k_cache_map_path_capacity, cursor = name; *cursor && count-- > 0; cursor++)
	{
		char character = *cursor;

		if (character >= 'A' && character <= 'Z')
		{
			character += 'a' - 'A';
		}
		*cursor = character;
	}
}

// Writes the lowercase path of the map file into a buffer of k_cache_map_path_capacity bytes.
// Adds .map, but truncates the result if necessary, even within the extension.
// Only a name that starts with t:\ or w:\ in lower case keeps its folders. Any other loses all
// up to its last backslash and stands for a file in the disc's maps folder.
// @retail 0x214db0
void s_map_name::map_file_path_get(char *path) const
{
	char name[k_cache_map_path_capacity];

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
	char path[k_cache_map_path_capacity];
	long result = NONE;
	long index;

	path[0] = 0;
	((s_map_name const *)map_name)->map_file_path_get(path);
	for (index = 0; index < MAXIMUM_CACHE_FILES; index++)
	{
		if (!string_compare_ignore_case(path, cache_file_map_path(index)))
		{
			result = index;
			break;
		}
	}
	return result;
}

// Finds the record of the failed copies of a map, or NULL.
// @retail 0x214060
s_cache_copy_failure *cache_copy_find_failure(char const *map_name)
{
	s_cache_copy_failure *result;
	char path[k_cache_map_path_capacity];
	dword index;

	path[0] = 0;
	result = NULL;
	((s_map_name const *)map_name)->map_file_path_get(path);
	for (index = 0; index < k_cache_copy_failure_record_count; index++)
	{
		s_cache_copy_failure *failure = &g_cache_file_table.failures[index];

		if (!strcmp(path, failure->path))
		{
			result = failure;
			break;
		}
	}
	return result;
}

// Clears the map's entire failure record after a successful copy so another map can use it.
// @retail 0x2141b0
void cache_copy_forget(char const *map_name)
{
	s_cache_copy_failure *failure = cache_copy_find_failure(map_name);

	if (failure)
	{
		memset(failure, 0, sizeof(*failure));
	}
}

// Counts a failed copy of a map, reusing the record with the oldest failure if the table is full.
// @retail 0x214100
void __stdcall cache_copy_record_failure(char const *map_name)
{
	s_map_file_path path;
	s_cache_copy_failure *failure;

	path.text[0] = 0;
	path.get(map_name);
	failure = cache_copy_find_failure(path.text);
	if (!failure)
	{
		dword index;

		for (index = 0; index < k_cache_copy_failure_record_count; index++)
		{
			s_cache_copy_failure *candidate = &g_cache_file_table.failures[index];

			if (!candidate->path[0])
			{
				failure = candidate;
				break;
			}
			if (!failure || candidate->last_failure_time < failure->last_failure_time)
			{
				failure = candidate;
			}
		}
		if (failure)
		{
			memcpy(failure->path, path.text, sizeof(path.text));
			failure->failure_count = 0;
		}
	}
	if (failure)
	{
		failure->last_failure_time = GetTickCount();
		failure->failure_count++;
		// The game repeats the lookup here and discards the result.
		cache_copy_find_failure(map_name);
	}
}

// Tells whether the map has failed too often to retry while its failure record lasts.
// @retail 0x2141d0
bool cache_copy_has_failed(char const *map_name)
{
	s_cache_copy_failure *failure = cache_copy_find_failure(map_name);
	long failure_count = 0;

	if (failure)
	{
		failure_count = failure->failure_count;
	}
	return failure_count >= k_maximum_map_copy_failures ? true : false;
}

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

// Runs the copy until it gives the buffer back to the texture cache. The texture cache calls this when
// it needs its memory back. The loop waits for each outstanding file operation to finish before it
// advances the copy. The two parameters belong to the texture cache's callback and are not used.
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
		g_cache_copy_globals.buffer = texture_cache_borrow_memory_with_timeout(
			_texture_loan_try_once, size, 0, 0, (long)cache_copy_buffer_reclaim);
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
		result = g_cache_copy_globals.requests[_cache_copy_request_current].priority;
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
	queued_path.get(g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name);
	if (!string_compare_ignore_case(path.text, queued_path.text))
	{
		result = g_cache_copy_globals.requests[_cache_copy_request_waiting].priority;
	}
	return result;
}

/* Returns the priority of the active or waiting copy of this map, or NONE if neither exists.
   The function stays out of line in map_load_request_get to match the original's code. */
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

// Tells whether a map is cached, has failed too often, is being copied, is waiting or has no request,
// in that order of precedence. The last comparison gives _map_location_queued or _map_location_none.
// @retail 0x213f10
long map_location_get(char const *map_name)
{
	s_map_file_path path;
	s_cache_copy_failure *failure;

	path.text[0] = 0;
	path.get(map_name);
	if (cache_file_find(path.text) != NONE)
	{
		return _map_location_cached;
	}
	failure = cache_copy_find_failure(map_name);
	if (failure && failure->failure_count >= k_maximum_map_copy_failures)
	{
		return _map_location_failed;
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

// Stops the copy in progress and skips to cleanup so the waiting map can start once this file closes.
// @retail 0x214990
void cache_copy_abort(void)
{
	if (g_cache_copy_globals.state && g_cache_copy_globals.state < _cache_copy_state_clean_up)
	{
		g_cache_copy_globals.result = _cache_copy_result_stopped;
		g_cache_copy_globals.state = _cache_copy_state_clean_up;
	}
}

// Requests a map copy at the given priority and returns true if the map is cached or the request is accepted.
// An existing request gets the new priority. A new request takes the only waiting slot and drops the map in it,
// unless that map has a higher priority. A map that has failed too often is refused.
// Even after a refusal, a waiting request with at least the current priority stops an active copy that has not
// reached cleanup.
// @retail 0x213d20
bool map_copy_request(char const *map_name, long priority)
{
	bool result = false;
	long location = map_location_get(map_name);
	char path[k_cache_map_path_capacity];

	path[0] = 0;
	((s_map_name const *)map_name)->map_file_path_get(path);

	// Only a new map competes for the waiting slot.
	if (location == _map_location_none)
	{
		if (!g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name[0] ||
			priority >= g_cache_copy_globals.requests[_cache_copy_request_waiting].priority)
		{
			memset(&g_cache_copy_globals.requests[_cache_copy_request_waiting], 0,
				sizeof(g_cache_copy_globals.requests[_cache_copy_request_waiting]));
			strncpy(g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name, path, k_cache_map_path_capacity);
			g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name[k_cache_map_path_capacity - 1] = 0;
			g_cache_copy_globals.requests[_cache_copy_request_waiting].priority = priority;
			result = true;
		}
	}
	else if (location == _map_location_copying)
	{
		if (map_names_equal(path, g_cache_copy_globals.requests[_cache_copy_request_current].map_name))
		{
			g_cache_copy_globals.requests[_cache_copy_request_current].priority = priority;
		}
		result = true;
	}
	else if (location == _map_location_queued)
	{
		if (map_names_equal(path, g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name))
		{
			g_cache_copy_globals.requests[_cache_copy_request_waiting].priority = priority;
		}
		result = true;
	}
	else if (location == _map_location_cached)
	{
		result = true;
	}

	// Recheck both priorities even if this request was refused.
	if (g_cache_copy_globals.requests[_cache_copy_request_current].map_name[0] &&
		g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name[0] &&
		g_cache_copy_globals.requests[_cache_copy_request_waiting].priority >=
			g_cache_copy_globals.requests[_cache_copy_request_current].priority)
	{
		cache_copy_abort();
	}
	return result;
}
