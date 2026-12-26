// @flags /O2 /Ob1 /Gr
// A save write uses the existing directory unless a new display name requires a copy first.

#include "base_definitions.h"
#include "saved_game_file_tasks.h"
#include "saved_game_file_writes.h"
#include "saved_game_storage.h"
#include "saved_game_locations.h"
#include "saved_game_catalog.h"
#include "saved_game_file_lock.h"

struct s_saved_game_file;

// The inline depth is set here to match the original's code.
#pragma inline_depth(1)
// Queues a saved file write, copying to a new directory first if the display name changes.
// A rename waits for the file lock to use the shared copy buffer.
// The worker tries to delete the old save before writing the main data.
// @retail 0x2173d0
bool saved_game_file_write_async(long file_index, wchar_t const *new_name, void *buffer, dword size,
	s_saved_game_file_task *task)
{
	(void)&buffer;
	(void)&size;
	(void)&task;
	bool queued = false;
	s_saved_game_file_task *write_task = task;
	s_saved_game_file_location location;
	location.name[0] = 0;
	location.display_name[0] = 0;
	if (saved_game_file_get_location(file_index, &location))
	{
		// Both paths store the file record in the task's path buffer.
		s_saved_game_file *file;
		if (saved_game_has_name_change(file_index, (word const *)new_name))
		{
			if (!g_saved_game_storage_cache)
				goto return_result;
			bool *lock_free;
			saved_game_file_acquire_lock(file_index, &lock_free);
			s_saved_game_file *file_storage =
				(s_saved_game_file *)((byte *)write_task + offsetof(s_saved_game_file_task, path));
			if (!file_storage)
				goto return_result;
			file = saved_game_file_new_from_id(file_storage, file_index, new_name,
				(s_saved_game_file_location const *)&location,
				((s_saved_game_storage_cache *)g_saved_game_storage_cache)->copy_buffer, lock_free);
		}
		else
		{
			s_saved_game_file *file_storage =
				(s_saved_game_file *)((byte *)write_task + offsetof(s_saved_game_file_task, path));
			if (!file_storage)
				goto return_result;
			file = saved_game_file_new(file_storage, file_index, (s_saved_game_file_location const *)&location);
		}

		// An unchanged name starts in the copy_done state, so the first turn writes the main save.
		if (file)
			queued = saved_game_file_copy_begin(buffer, size, false, write_task);
	}
return_result:
	return queued;
}
#pragma inline_depth(255)
