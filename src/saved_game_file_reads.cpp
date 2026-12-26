// @flags /O2 /arch:SSE /Gr
// Built-in saves come from the cache. Stored saves use a background task to read and verify the file.

#include "base_definitions.h"
#include "saved_game_file_tasks.h"
#include "saved_game_storage.h"
#include <string.h>
#include "saved_game_file_reads.h"
#include "saved_game_locations.h"
#include "string_append.h"
#include "saved_game_directory_scan.h"

struct s_profile_file_location : s_saved_game_file_location
{
	/* The local copies used to read, create and delete saves all have four bytes after the location. */
	byte unknown40[4];
};

void sound_system_update_while_waiting(void);
bool saved_game_file_read_async(long file_index, void *buffer, long size, s_saved_game_file_task *task);

struct s_saved_game_file_path
{
	char text[0x100];

	bool build(const char *directory, long type)
	{
		return saved_game_compose_file_path(directory, text, type);
	}
};

// Waits for a saved file read to finish, records any task error and returns whether it succeeded.
// @retail 0x2161d0
bool saved_game_file_read_blocking(long file_index, void *buffer, long size)
{
	bool result = false;
	s_saved_game_file_task task;

	if (saved_game_file_read_async(file_index, buffer, size, &task))
	{
		if (!task.done)
		{
			while (!task.done)
			{
				SwitchToThread();
				sound_system_update_while_waiting();
			}
		}
		result = task.succeeded;
		if (!result)
			g_saved_game_storage_globals.last_error = task.state;
	}
	return result;
}

// With the cache present, built-in reads finish immediately. Disk reads require a recognized
// language in the cached or retained location.
// @retail 0x2162b0
bool saved_game_file_read_async(long file_index, void *buffer, long size, s_saved_game_file_task *task)
{
	bool result = false;

	if (SAVED_GAME_INDEX_IS_BUILTIN(file_index) && g_saved_game_storage_cache)
	{
		s_saved_game_storage_cache *files = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
		long index = SAVED_GAME_INDEX_SLOT(file_index);
		long bounded_index = index < 0 ? 0 : index > files->builtin_file_count - 1 ? files->builtin_file_count - 1 :
			index;
		if (bounded_index == index && (dword)size <= sizeof(files->builtin_files[index].data))
		{
			memcpy(buffer, files->builtin_files[index].data, size);
			task->done = true;
			task->succeeded = true;
			task->state = _saved_game_error_none;
			task->progress = 1.0f;
			result = true;
		}
	}
	else
	{
		s_profile_file_location location;
		s_saved_game_file_path path;
		location.name[0] = 0;
		location.display_name[0] = 0;
		path.text[0] = 0;
		if (saved_game_file_get_location(file_index, &location) && location.language != -1)
		{
			path.build(location.name, location.type);
			result = saved_game_file_read_begin(buffer, size, false, task, path.text);
		}
	}
	return result;
}
