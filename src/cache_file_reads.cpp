// @flags /O2 /Gr

#include "base_definitions.h"
#include <xtl.h>
#include "map_tags_and_load_progress.h"
#include <string.h>
#include "map_file_path.h"
#include "cache_file_slots.h"
#include "cache_file_cleanup.h"
#include "cache_file_record.h"
#include "cache_file_reads.h"

#include "async.h"
#include "async_write.h"

/* Returns the map that the top two bits of a location name: NONE for the current one, 0 the main menu, 1 the
   shared map and 2 the campaign shared map, as in cache_file_slot_from_type. */
static inline long cache_location_file_type(dword location)
{
	long type = NONE;

	switch (location >> 30)
	{
	case 0:
		type = NONE;
		break;
	case 1:
		type = 0;
		break;
	case 2:
		type = 1;
		break;
	case 3:
		type = 2;
		break;
	}
	return type;
}

/* Returns the handle of the cache file for such a type. Nothing calls this function;
   cache_file_queue_location_read makes the same choice itself. */
static inline HANDLE cache_file_handle(long type)
{
	HANDLE handle = g_cache_file_table.files[g_cache_file_table.current].handle;

	switch (type)
	{
	case 0:
		handle = g_cache_file_table.files[2].handle;
		break;
	case 1:
		handle = g_cache_file_table.files[0].handle;
		break;
	case 2:
		handle = g_cache_file_table.files[1].handle;
		break;
	}
	return handle;
}

// Queues a read from the cache file that the top two bits of the location name. The other 30 bits are the
// offset in that file. type is the category of the task, and the result is its number.
// @retail 0x213760
long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority)
{
	HANDLE file = g_cache_file_table.files[g_cache_file_table.current].handle;
	long file_type = cache_location_file_type(location);
	switch (file_type)
	{
	case 0:
		file = g_cache_file_table.files[2].handle;
		break;
	case 1:
		file = g_cache_file_table.files[0].handle;
		break;
	case 2:
		file = g_cache_file_table.files[1].handle;
		break;
	}

	s_file_handle handle;

	handle.handle = file;
	return async_read_queue_task(handle, buffer, size, location & 0x3fffffff, type, priority, bytes_read, done);
}

// Reads the header (0x800 bytes) of the map file that a name stands for. False if that fails or the header is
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
		if (ReadFile(file, header, 0x800, &bytes_read, NULL) && bytes_read == 0x800 && cache_header_verify(header))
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
    data[0x20] = 0;
    data[0x120] = 0;
    data[0x198] = 0;
    data[0x1bc] = 0;
}

/* Opens six cache slots and deletes slots 6 through 19. The first size mismatch also deletes all later
   slots before resizing begins. Invalid maps lose their in-memory headers. Slot 1 must match the
   campaign shared map's identifier on disk. */
// @retail 0x213970
void cache_files_open_slots(void)
{
    /* whether the main menu, the shared map and the campaign shared map are in their slots */
    bool valid_types[3];
    memset(valid_types, 1, sizeof(valid_types));
    bool remove_later = true;
    cache_files_delete_range(6, 20);
    for (long index = 0; index < 6; index++)
    {
        s_cache_file *file = &g_cache_file_table.files[index];
        char path[256];
        cache_file_path_from_slot(index, path, sizeof(path));
        dword expected_size = cache_file_size_limit(index);
        bool volatile done;
        s_file_handle *handle = (s_file_handle *)&g_cache_file_table.files[index].handle;
        async_open_queue_task(path, 3, 3, 1, 0, 6, handle, &done);
        cache_wait_for_completion(&done);
        bool valid = false;
        bool keep_open = false;
        if (handle->handle != INVALID_HANDLE_VALUE)
        {
            dword size;
            async_size_queue_task(*handle, 0, 6, &size, &done);
            cache_wait_for_completion(&done);
            if (size != expected_size)
            {
                if (remove_later)
                {
                    cache_files_delete_range(index + 1, 6);
                    remove_later = false;
                }
                bool resized;
                async_resize_queue_task(*handle, expected_size, 0, 6, &resized, &done);
                cache_wait_for_completion(&done);
                if (resized)
                {
                    dword bytes_written;
                    /* Only the four strings are initialized before the whole header is written. */
                    s_cache_header empty_header;
                    cache_header_initialize_strings(&empty_header);
                    async_write_queue_task_no_flush(*handle, &empty_header, 0x800, 0, 0, 6, &bytes_written, &done);
                    cache_wait_for_completion(&done);
                    if (bytes_written == 0x800)
                        keep_open = true;
                }
            }
            else
            {
                keep_open = true;
                if (cache_file_header_read(index))
                {
                    valid = true;
                    if (index >= 1 && index <= 1)
                    {
                        s_cache_header header;
                        cache_header_initialize_strings(&header);
                        valid = cache_file_read_map_header((char const *)file + 0x24, &header);
                        if (valid)
                            valid = *(long *)((byte *)file + 0x148) == *(long *)((byte *)&header + 0x144);
                        /* This is never true, because only slot 1 gets here. The test would compare the
                           times of the maps that this map depends on with those that its header names. */
                        if (valid && index != 0 && index != 1)
                        {
                            for (long type = 0; type < 3; type++)
                            {
                                if (*((byte *)file + 0x178 + type))
                                {
                                    FILETIME const *current = (FILETIME const *)((byte *)cache_file_from_type(type) + 0x17c);
                                    FILETIME const *stored = (FILETIME const *)((byte *)file + 0x184 + type * 8);
                                    valid = valid_types[type];
                                    if (valid)
                                        valid = CompareFileTime(current, stored) == 0;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (!keep_open && handle->handle != INVALID_HANDLE_VALUE)
        {
            async_close_queue_task(*handle, 0, 6, &done);
            cache_wait_for_completion(&done);
            handle->handle = INVALID_HANDLE_VALUE;
        }
        if (!valid)
        {
            memset(file->header, 0, sizeof(file->header));
            switch (index)
            {
            case 0: valid_types[1] = false; break;
            case 1: valid_types[2] = false; break;
            case 2: valid_types[0] = false; break;
            }
        }
    }
}
