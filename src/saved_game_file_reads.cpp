// @flags /O2 /arch:SSE /Gr
// Reads the data of a save by its file index. Built-in saves come from the cache. For stored saves a background
// task reads the file and checks the signature behind the data, which shows whether anything changed it.

#include "base_definitions.h"
#include <xtl.h>
#include "saved_game_file_tasks.h"
#include "saved_game_storage.h"
#include <string.h>
#include "saved_game_file_reads.h"
#include "saved_game_locations.h"
#include "saved_game_directory_scan.h"
#include "sound_playback.h"

struct s_saved_game_read_location : s_saved_game_file_location
{
	/* The local copies used to read, create and delete saves all have four bytes after the location, to match
	   the original's code. */
	byte unused_after_location[4];
};

bool saved_game_file_read_async(long file_index, void *buffer, long data_size_bytes, s_saved_game_file_task *task);

struct s_saved_game_file_path
{
	char text[k_saved_game_path_capacity];

	/* Joins a save's directory and the data file's name for its type and always returns true. */
	bool build(const char *directory, long type)
	{
		return saved_game_compose_file_path(directory, text, type);
	}
};

// Reads a save's data, keeps sound running while it waits and returns whether the read succeeded.
// Only a completed, unsuccessful task updates last_error.
// A failed signature check leaves the data in the caller's buffer.
// @retail 0x2161d0
bool saved_game_file_read_blocking(long file_index, void *buffer, long data_size_bytes)
{
	bool succeeded = false;
	s_saved_game_file_task task;

	if (saved_game_file_read_async(file_index, buffer, data_size_bytes, &task))
	{
		if (!task.done)
		{
			while (!task.done)
			{
				SwitchToThread();
				sound_system_update_while_waiting();
			}
		}
		succeeded = task.succeeded;
		if (!succeeded)
			g_saved_game_storage_globals.last_error = task.error;
	}
	return succeeded;
}

// Returns true if it copies a built-in save from the cache or queues a disk read.
// The copy finishes at once. A queued read can still fail. It sets task->done when it finishes
// and reports its result in task->succeeded. A disk read requires a location with a recognized language.
// The directory scan gets the language from the save name's type prefix. If no prefix matches,
// the scan still lists the save but leaves its language at NONE, so the read cannot start.
// Without the cache, even a built-in index goes through the location lookup. The game keeps the
// locations of signed-in disk profiles for later reads. For built-ins it keeps only the index, so the
// lookup can return true with whatever location the list entry last held. The data of a built-in exists
// only in the cache.
// @retail 0x2162b0
bool saved_game_file_read_async(long file_index, void *buffer, long data_size_bytes, s_saved_game_file_task *task)
{
	bool result = false;

	if (SAVED_GAME_INDEX_IS_BUILTIN(file_index) && g_saved_game_storage_cache)
	{
		s_saved_game_storage_cache *files = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
		long index = SAVED_GAME_INDEX_SLOT(file_index);
		// The slot is in range if limiting it to the list leaves it unchanged.
		long bounded_index = index < 0 ? 0 :
			index > files->builtin_file_count - 1 ? files->builtin_file_count - 1 : index;
		if (bounded_index == index && (dword)data_size_bytes <= sizeof(files->builtin_files[index].data))
		{
			memcpy(buffer, files->builtin_files[index].data, data_size_bytes);
			task->done = true;
			task->succeeded = true;
			task->error = _saved_game_error_none;
			task->progress = 1.0f;
			result = true;
		}
	}
	else
	{
		s_saved_game_read_location location;
		s_saved_game_file_path path;
		location.directory[0] = 0;
		location.display_name[0] = 0;
		path.text[0] = 0;
		if (saved_game_file_get_location(file_index, &location) && location.language != NONE)
		{
			path.build(location.directory, location.type);
			result = saved_game_file_read_begin(buffer, data_size_bytes, false, task, path.text);
		}
	}
	return result;
}
