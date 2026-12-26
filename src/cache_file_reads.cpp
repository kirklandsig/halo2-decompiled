// @flags /O2 /Gr
/* Reads from the cache files on the hard disk, and opens them all at startup. */

#include "base_definitions.h"
#include <xtl.h>
#include "map_tags_and_load_progress.h"
#include <string.h>
#include "map_file_path.h"
#include "cache_file_slots.h"
#include "cache_file_cleanup.h"
#include "cache_file_record.h"
#include "cache_file_reads.h"
#include "files.h"

#include "async.h"
#include "async_write.h"
#include "async_file_tasks.h"
#include "cache_copy_globals.h"
#include <stddef.h>

enum
{
	/* A location in a cache file: the top two bits name the map, and the others are the offset. */
	k_cache_location_map_shift = 30,
	k_cache_location_offset_mask = 0x3fffffff,

	/* Slots beyond those of the game, whose files are deleted if there are any. */
	k_deleted_cache_file_slot_limit = 20
};

/* Returns the map that the top two bits of a location name: NONE for the current one, or an e_map_dependency. */
static inline long cache_location_file_type(dword location)
{
	long type = NONE;

	switch (location >> k_cache_location_map_shift)
	{
	case 0:
		type = NONE;
		break;
	case 1 + _map_dependency_main_menu:
		type = _map_dependency_main_menu;
		break;
	case 1 + _map_dependency_shared:
		type = _map_dependency_shared;
		break;
	case 1 + _map_dependency_campaign_shared:
		type = _map_dependency_campaign_shared;
		break;
	}
	return type;
}

/* Returns the handle of the cache file for such a map. Nothing calls this function;
   cache_file_queue_location_read makes the same choice itself. */
static inline HANDLE cache_file_handle(long type)
{
	HANDLE handle = g_cache_file_table.files[g_cache_file_table.current].handle;

	switch (type)
	{
	case _map_dependency_main_menu:
		handle = g_cache_file_table.files[_cache_file_slot_main_menu].handle;
		break;
	case _map_dependency_shared:
		handle = g_cache_file_table.files[_cache_file_slot_shared].handle;
		break;
	case _map_dependency_campaign_shared:
		handle = g_cache_file_table.files[_cache_file_slot_campaign_shared].handle;
		break;
	}
	return handle;
}

// Queues a read from the cache file that the top two bits of the location name. category is an
// e_async_task_purpose, and the result is the number of the task.
// @retail 0x213760
long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done,
	long category, long priority)
{
	HANDLE file = g_cache_file_table.files[g_cache_file_table.current].handle;
	long file_type = cache_location_file_type(location);
	switch (file_type)
	{
	case _map_dependency_main_menu:
		file = g_cache_file_table.files[_cache_file_slot_main_menu].handle;
		break;
	case _map_dependency_shared:
		file = g_cache_file_table.files[_cache_file_slot_shared].handle;
		break;
	case _map_dependency_campaign_shared:
		file = g_cache_file_table.files[_cache_file_slot_campaign_shared].handle;
		break;
	}

	s_file_handle handle;

	handle.handle = file;
	return async_read_queue_task(handle, buffer, size, location & k_cache_location_offset_mask, category, priority,
		bytes_read, done);
}

// Reads the header of the map file that a name stands for. False if that fails or the header is
// not valid.
// @retail 0x213800
bool cache_file_read_map_header(char const *map_name, s_cache_header *header)
{
	s_map_file_path path;
	path.text[0] = 0;
	bool result = false;
	path.get(map_name);
	HANDLE file = CreateFile(path.text, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		DWORD bytes_read;
		if (ReadFile(file, header, sizeof(*header), &bytes_read, NULL) && bytes_read == sizeof(*header) &&
			cache_header_verify(header))
			result = true;
		CloseHandle(file);
	}
	return result;
}

PRIVATE inline void cache_wait_for_completion(bool volatile *done)
{
	if (!*done)
	{
		while (!*done)
			SwitchToThread();
	}
}

/* Empties the same four strings as the constructors of s_cache_initial_header. */
PRIVATE inline void cache_header_initialize_strings(s_cache_header *header)
{
	byte *data = (byte *)header;
	data[offsetof(s_cache_header, map_file_path)] = 0;
	data[offsetof(s_cache_header, build_version)] = 0;
	data[offsetof(s_cache_header, name)] = 0;
	data[offsetof(s_cache_header, current_map.map_name)] = 0;
}

/* The place of a field of the map's header (s_cache_header, s_copy_header_view) in a cache file. */
#define CACHE_FILE_HEADER_OFFSET(type, field) (offsetof(s_cache_file, header) + offsetof(type, field))

/* Opens the cache files of all slots and deletes those of slots that the game does not have. The first size
   mismatch also deletes all later slots before resizing begins. Invalid maps lose their in-memory headers. The
   campaign shared map must have the identifier of the one on the disc. */
// @retail 0x213970
void cache_files_open_slots(void)
{
	/* whether each e_map_dependency is in its slot */
	bool valid_types[k_map_dependency_count];
	memset(valid_types, 1, sizeof(valid_types));
	bool delete_remaining_slots_on_mismatch = true;
	cache_files_delete_range(k_cache_file_slot_count, k_deleted_cache_file_slot_limit);
	for (long index = 0; index < k_cache_file_slot_count; index++)
	{
		s_cache_file *file = &g_cache_file_table.files[index];
		char path[k_file_path_capacity];
		cache_file_path_from_slot(index, path, sizeof(path));
		dword expected_size = cache_file_size_limit(index);
		bool volatile done;
		s_file_handle *handle = (s_file_handle *)&g_cache_file_table.files[index].handle;
		async_open_queue_task(path, _async_file_access_read | _async_file_access_write, _async_file_open_or_create,
			_async_file_flag_no_buffering, _async_category_map_slots, k_async_priority_waited_for, handle, &done);
		cache_wait_for_completion(&done);

		/* A slot can be ready for another copy even when it holds no valid map. */
		bool map_valid = false;
		bool keep_open = false;
		if (handle->handle != INVALID_HANDLE_VALUE)
		{
			dword size;
			async_size_queue_task(*handle, _async_category_map_slots, k_async_priority_waited_for, &size, &done);
			cache_wait_for_completion(&done);
			if (size != expected_size)
			{
				if (delete_remaining_slots_on_mismatch)
				{
					cache_files_delete_range(index + 1, k_cache_file_slot_count);
					delete_remaining_slots_on_mismatch = false;
				}
				bool resized;
				async_resize_queue_task(*handle, expected_size, _async_category_map_slots,
					k_async_priority_waited_for, &resized, &done);
				cache_wait_for_completion(&done);
				if (resized)
				{
					dword bytes_written;
					/* Only the four strings are initialized before the whole header is written. */
					s_cache_header empty_header;
					cache_header_initialize_strings(&empty_header);
					async_write_queue_task_no_flush(*handle, &empty_header, sizeof(empty_header), 0,
						_async_category_map_slots, k_async_priority_waited_for, &bytes_written, &done);
					cache_wait_for_completion(&done);
					if (bytes_written == sizeof(empty_header))
						keep_open = true;
				}
			}
			else
			{
				keep_open = true;
				if (cache_file_header_read(index))
				{
					map_valid = true;
					if (index >= _cache_file_slot_campaign_shared && index <= _cache_file_slot_campaign_shared)
					{
						s_cache_header header;
						cache_header_initialize_strings(&header);
						map_valid = cache_file_read_map_header(
							(char const *)file + CACHE_FILE_HEADER_OFFSET(s_cache_header, map_file_path), &header);
						if (map_valid)
							map_valid = *(long *)((byte *)file + CACHE_FILE_HEADER_OFFSET(s_cache_header, map_value)) ==
								*(long *)((byte *)&header + offsetof(s_cache_header, map_value));
						/* This is never true, because only the campaign shared map gets here. The test would compare the
						   times of the maps that this map depends on with those that its header names. */
						if (map_valid && index != _cache_file_slot_shared && index != _cache_file_slot_campaign_shared)
						{
							for (long type = 0; type < k_map_dependency_count; type++)
							{
								if (*((byte *)file + CACHE_FILE_HEADER_OFFSET(s_copy_header_view, dependencies_required) + type))
								{
									FILETIME const *current = (FILETIME const *)((byte *)cache_file_from_type(type) +
										CACHE_FILE_HEADER_OFFSET(s_copy_header_view, source_time));
									FILETIME const *stored = (FILETIME const *)((byte *)file +
										CACHE_FILE_HEADER_OFFSET(s_copy_header_view, dependency_times) + type * sizeof(FILETIME));
									map_valid = valid_types[type];
									if (map_valid)
										map_valid = CompareFileTime(current, stored) == 0;
								}
							}
						}
					}
				}
			}
		}
		if (!keep_open && handle->handle != INVALID_HANDLE_VALUE)
		{
			async_close_queue_task(*handle, _async_category_map_slots, k_async_priority_waited_for, &done);
			cache_wait_for_completion(&done);
			handle->handle = INVALID_HANDLE_VALUE;
		}
		if (!map_valid)
		{
			memset(file->header, 0, sizeof(file->header));
			switch (index)
			{
			case _cache_file_slot_shared:
				valid_types[_map_dependency_shared] = false;
				break;
			case _cache_file_slot_campaign_shared:
				valid_types[_map_dependency_campaign_shared] = false;
				break;
			case _cache_file_slot_main_menu:
				valid_types[_map_dependency_main_menu] = false;
				break;
			}
		}
	}
}
