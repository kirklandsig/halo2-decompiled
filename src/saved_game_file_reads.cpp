// @flags /O2 /arch:SSE /Gr
// Built-in saves come from the cache. Stored saves use a background task to read and verify the file.

#include "base_definitions.h"
#include "saved_game_file_tasks.h"
#include "saved_game_storage.h"
#include <string.h>

struct s_profile_file_location
{
	char name[0x14];
	wchar_t display_name[0x12];
	long type;
	byte unknown3c;
	char language;
	byte unknown3e[2];
	/* The local copies used to read, create and delete saves all have four bytes after the location. */
	byte unknown40[4];
};

struct s_cached_profile_files
{
	long count;
	struct
	{
		long unknown0;
		byte profile[0x1e0];
	} entries[1];
};

extern void *g_saved_game_storage_cache;

void sound_system_update_while_waiting(void);
bool saved_game_file_get_location(long file_index, void *location);
const char *saved_game_type_get_storage_name(long type);
char *string_append_suffix(char *path, const char *suffix);
bool saved_game_file_read_begin(void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task, const char *path);
bool saved_game_file_read_async(long file_index, void *buffer, long size, s_saved_game_file_task *task);
bool saved_game_compose_file_path(const char *directory, char *path, long type);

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

	if ((bool)(((dword)file_index >> 21) & 1) && g_saved_game_storage_cache)
	{
		s_cached_profile_files *files = (s_cached_profile_files *)g_saved_game_storage_cache;
		long index = (file_index >> 8) & 0x1fff;
		long bounded_index = index < 0 ? 0 : index > files->count - 1 ? files->count - 1 : index;
		if (bounded_index == index && (dword)size <= 0x1e0)
		{
			memcpy(buffer, files->entries[index].profile, size);
			task->done = true;
			task->succeeded = true;
			task->state = 0;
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
