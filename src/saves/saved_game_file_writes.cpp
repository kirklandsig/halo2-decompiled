// @flags /O2 /Ob1 /Gr
// Queues the write of a save by its file index. The write uses the existing directory unless the display name
// changes. A rename creates a new directory and copies the auxiliary file there if it opens.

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
// Returns true if it queues a write of size bytes to the save.
// A change of display name makes this a rename. A rename needs the cache, because all renames share its copy
// buffer. This function waits for the file lock that guards the buffer before it queues the task.
// The worker prepares the new directory and copies the auxiliary file if it opens.
// It tries to delete the old save before writing the main data.
// @retail 0x2173d0
bool saved_game_file_write_async(long file_index, wchar_t const *new_name, void *buffer, dword size,
	s_saved_game_file_task *task)
{
	// Taking the addresses keeps these arguments on the stack, to match the original's code.
	(void)&buffer;
	(void)&size;
	(void)&task;
	bool queued = false;
	s_saved_game_file_task *write_task = task;
	s_saved_game_file_location location;
	location.directory[0] = 0;
	location.display_name[0] = 0;
	if (saved_game_file_get_location(file_index, &location))
	{
		// Both ways store the file record in write_task->path. The address is counted in bytes because a compiler
		// that sees the member leaves out the tests for NULL, which the original's code has.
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
			file = saved_game_file_new_for_rename(file_storage, file_index, new_name,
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

		// With the same name, the file record starts at _saved_game_file_copy_done.
		// The worker skips the copy and writes the main save on its first turn.
		if (file)
			queued = saved_game_file_write_begin(buffer, size, false, write_task);
	}
return_result:
	return queued;
}
#pragma inline_depth(255)
