// @flags /O2 /arch:SSE /Gr
/* Runs file operations through the asynchronous task queue in async.cpp. Start with async_read_queue_task
   and its worker callback async_read_task_step. Except for whole-file copies, the function that ends in
   _queue_task queues the operation, and the callback above it does the work on the worker's thread.
   async_copy_file queues its own callback.
   Long reads, writes and copies of a part of a file go in steps to leave room for more urgent tasks. There
   are also whole-file loads and copies, opens, resizes, size requests, flushes and closes.
   async_copy_file and the functions that end in _blocking wait for the worker.
   async_task_should_run_before orders reads within a priority. */

#include "base_definitions.h"
#include "async.h"
#include <xtl.h>
#include <string.h>
#include "async_file_tasks.h"
#include "string_append.h"
#include "file_reference_path.h"
#include "files.h"

enum
{
	k_async_file_default_step_bytes = 0x40000,
	k_async_copy_buffer_size = 0x10000
};

// The steps of async_copy_file_callback
enum
{
	_async_copy_seek_source = 0,
	_async_copy_seek_destination = 1,
	_async_copy_read = 2,
	_async_copy_write = 3,
	_async_copy_done = 4
};

/* The most bytes that async_read_task_step and async_write_task_step move in one step. async_copy_range_task_step
   keeps to both limits. */
dword g_async_file_max_read_bytes = k_async_file_default_step_bytes;
dword g_async_file_max_write_bytes = k_async_file_default_step_bytes;

// Copies a string like strncpy, but always ends the copy with a zero.
static inline void string_copy_bounded(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

// Moves the file position to an offset from the start. Returns false if SetFilePointer returns
// INVALID_SET_FILE_POINTER, even if the seek succeeds at that offset. async_copy_range_task_step
// uses this inline form and not file_seek_from_start, to match the original's code.
static inline bool file_set_position_inline(HANDLE file, long offset, LONG high)
{
	return SetFilePointer(file, offset, &high, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
}

// Cuts the next token off a string and returns it, or NULL if none is left. Skips repeated delimiters, ends the
// token with a zero in place and gives the rest of the string in next for the following call.
static inline char *string_next_token(char *string, char const *delimiters, char **next)
{
	char *end = string;
	char *token;

	if (end)
	{
		end += strspn(end, delimiters);
		if (!*end)
			end = NULL;
	}
	token = end;
	if (end)
	{
		end = strpbrk(end, delimiters);
		if (end)
			*end++ = 0;
	}
	*next = end;
	return token;
}

// Moves the file position to an offset from the start. Returns the new position or INVALID_SET_FILE_POINTER on failure.
// @retail 0x1a08d0
DWORD file_seek_from_start(HANDLE file, long offset)
{
	LONG high = 0;

	return SetFilePointer(file, offset, &high, FILE_BEGIN);
}

// Opens the task's file and stores the handle in the caller's s_file_handle, INVALID_HANDLE_VALUE on failure.
// If the first open fails and create_path is set, tries to create the directories and opens the file again.
// @retail 0x1a08f0
long __stdcall async_open_task_run(s_async_task *task)
{
	s_create_file_task *create = &task->create_file;

	create->file->handle = CreateFileA(create->path, create->access, create->share_mode,
		NULL, create->creation_disposition, create->flags, NULL);
	if (create->file->handle == INVALID_HANDLE_VALUE && create->create_path)
	{
		char directory[k_file_path_capacity];
		char path[k_file_path_capacity];
		char *next;
		char *token;

		// Look ahead one component so the file name never becomes a directory.
		directory[0] = 0;
		string_copy_bounded(path, create->path, sizeof(path));
		token = string_next_token(path, "\\", &next);
		string_copy_bounded(directory, "", sizeof(directory));
		while (token)
		{
			string_append_suffix(directory, token);
			token = string_next_token(next, "\\", &next);
			if (token)
				CreateDirectoryA(directory, NULL);
			string_append_suffix(directory, "\\");
		}
		create->file->handle = CreateFileA(create->path, create->access, create->share_mode,
			NULL, create->creation_disposition, create->flags, NULL);
	}
	return _async_callback_complete;
}

/* Queues a task to open a file with the requested access and creation mode. The path must remain valid
   until completion. */
// @retail 0x1a0b40
long async_open_queue_task(
	char const *path,
	dword access_flags,
	long disposition,
	dword file_flags,
	long category,
	long priority,
	s_file_handle *file,
	bool volatile *done)
{
	bool create_path = false;
	dword access = 0;
	dword share_mode = 0;
	dword flags = 0;
	dword creation_disposition;
	s_async_task task;

	memset(&task, 0, sizeof(task));

	// Translate the open mode. Only one mode retries after making missing directories.
	switch (disposition)
	{
	case _async_file_open_existing:
		creation_disposition = OPEN_EXISTING;
		break;
	case _async_file_replace_or_create:
		creation_disposition = CREATE_ALWAYS;
		break;
	case _async_file_only_if_absent:
		creation_disposition = CREATE_NEW;
		break;
	case _async_file_open_or_create:
	case _async_file_open_or_create_with_directories:
		creation_disposition = OPEN_ALWAYS;
		break;
	case _async_file_empty_existing:
		creation_disposition = TRUNCATE_EXISTING;
		break;
	default:
		__assume(0);
	}

	if (disposition == _async_file_open_or_create_with_directories)
		create_path = true;

	// A writer needs exclusive access. Readers can share the file.
	if (access_flags & _async_file_access_read)
		access = GENERIC_READ;
	if (access_flags & _async_file_access_write)
		access |= GENERIC_WRITE;
	else
		share_mode = FILE_SHARE_READ;

	// Random access takes precedence if both access patterns were requested.
	if (file_flags & _async_file_flag_no_buffering)
		flags = FILE_FLAG_NO_BUFFERING;
	if (file_flags & _async_file_flag_random_access)
		flags |= FILE_FLAG_RANDOM_ACCESS;
	else if (file_flags & _async_file_flag_sequential_access)
		flags |= FILE_FLAG_SEQUENTIAL_SCAN;

	task.create_file.path = path;
	task.create_file.access = access;
	task.create_file.share_mode = share_mode;
	task.create_file.creation_disposition = creation_disposition;
	task.create_file.flags = flags;
	task.create_file.file = file;
	task.create_file.create_path = create_path;
	return async_task_submit(priority, &task, category, async_open_task_run, done);
}

/* Performs one step of copying the source file to the start of the destination and returns 1
   when the task ends, including on error. The worker alternates reads and writes after both seeks.
   The first short read ends the copy after the write, even if it reads zero bytes.
   A short write can still count as success. Any old destination tail remains. */
// @retail 0x1a0c90
long __stdcall async_copy_file_callback(s_async_task *task)
{
	s_copy_file_task *copy = &task->copy_file;
	byte finished = false;
	bool error = false;

	switch (copy->state)
	{
	case _async_copy_seek_source:
		if (copy->source.handle == INVALID_HANDLE_VALUE)
		{
			error = true;
			break;
		}
		copy->state = _async_copy_seek_destination;
		copy->size = GetFileSize(copy->source.handle, NULL);
		error = file_seek_from_start(copy->source.handle, 0) != 0;
		break;
	case _async_copy_seek_destination:
		copy->state = _async_copy_read;
		if (copy->destination.handle == INVALID_HANDLE_VALUE)
		{
			error = true;
			break;
		}
		error = file_seek_from_start(copy->destination.handle, 0) != 0;
		break;
	case _async_copy_read:
		error = !ReadFile(copy->source.handle, copy->buffer, k_async_copy_buffer_size, &copy->bytes_read, NULL);
		copy->state = _async_copy_write;
		break;
	case _async_copy_write:
	{
		DWORD bytes_written = k_async_copy_buffer_size;

		error = !WriteFile(copy->destination.handle, copy->buffer, copy->bytes_read, &bytes_written, NULL);
		// As in the original, a successful short write skips the rest of this block.
		copy->bytes_written += bytes_written;
		copy->state = _async_copy_read;
		if (copy->bytes_read < k_async_copy_buffer_size)
			copy->state = _async_copy_done;
		break;
	}
	case _async_copy_done:
		finished = true;
		break;
	default:
		break;
	}

	// Publish success only on the turn after the last write. An error ends the task at once.
	if (error)
	{
		finished = true;
		*copy->success = false;
	}
	else if (finished)
	{
		*copy->success = true;
	}
	return finished != false;
}

/* Copies the source file to the start of the destination and returns whether that worked. A short write can
   still count as success. Waits for the copy to finish because the worker uses the buffer and success flag on
   this stack. The pragmas are there to match the original's code. */
#pragma inline_depth(0)
// @retail 0x1a0da0
bool async_copy_file(s_file_handle source, s_file_handle destination, long category)
{
	byte buffer[k_async_copy_buffer_size];
	bool success = false;
	bool volatile done = false;

	if (source.handle != INVALID_HANDLE_VALUE && destination.handle != INVALID_HANDLE_VALUE)
	{
		s_async_task task;

		memset(&task, 0, sizeof(task));

		task.copy_file.state = _async_copy_seek_source;
		task.copy_file.source = source;
		task.copy_file.destination = destination;
		task.copy_file.buffer = buffer;
		task.copy_file.success = &success;
		async_task_submit(k_async_priority_waited_for, &task, category, async_copy_file_callback, &done);
		if (!done)
		{
			while (!done)
				SwitchToThread();
		}
	}
	return success;
}
#pragma inline_depth(255)

// Reads the next part of the requested range into the caller's buffer and moves the file offset on. Reports
// cumulative bytes after each read. A failed seek or short read ends the task early.
// @retail 0x1a0e70
long __stdcall async_read_task_step(s_async_task *task)
{
	s_read_position_task *read = &task->read_position;
	dword step_bytes = g_async_file_max_read_bytes;

	if (read->size - read->bytes_read <= step_bytes)
		step_bytes = read->size - read->bytes_read;
	DWORD bytes_this_step = 0;
	if (file_seek_from_start(read->file.handle, read->offset) != INVALID_SET_FILE_POINTER)
	{
		ReadFile(read->file.handle, (byte *)read->buffer + read->bytes_read, step_bytes, &bytes_this_step, NULL);
		read->bytes_read += bytes_this_step;
		read->offset += bytes_this_step;
		if (read->bytes_read_out)
			*read->bytes_read_out = read->bytes_read;
	}
	if (read->size == read->bytes_read || bytes_this_step < step_bytes)
		return _async_callback_complete;
	return _async_callback_continue;
}

// Queues a task to read from a file offset into the caller's buffer. bytes_read receives cumulative
// progress and stays untouched if the first seek fails.
// @retail 0x1a0f10
long async_read_queue_task(
	s_file_handle file,
	void *buffer,
	dword size,
	dword offset,
	long category,
	long priority,
	dword *bytes_read,
	bool volatile *done)
{
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.read_position.file = file;
	task.read_position.buffer = buffer;
	task.read_position.size = size;
	task.read_position.offset = offset;
	task.read_position.bytes_read_out = bytes_read;
	return async_task_submit(priority, &task, category, async_read_task_step, done);
}

// Writes the next part of the task's buffer to the file and flushes at the end if asked. Only the last
// write, including a short one, reports the total. A failed seek leaves the output at zero even after
// earlier writes and still allows a flush.
// @retail 0x1a0fb0
long __stdcall async_write_task_step(s_async_task *task)
{
	long finished = _async_callback_continue;
	s_write_position_task *write = &task->write_position;
	DWORD bytes_written = NONE;

	if (file_seek_from_start(write->file.handle, write->offset) != INVALID_SET_FILE_POINTER)
	{
		dword step_bytes = g_async_file_max_write_bytes;

		if (write->size - write->bytes_written <= step_bytes)
			step_bytes = write->size - write->bytes_written;
		WriteFile(write->file.handle, (byte const *)write->buffer + write->bytes_written, step_bytes, &bytes_written, NULL);
		write->bytes_written += bytes_written;
		write->offset += bytes_written;
		if (write->size != write->bytes_written && bytes_written >= step_bytes)
			goto step_done;
		if (write->bytes_written_out)
			*write->bytes_written_out = write->bytes_written;
	}
	finished = _async_callback_complete;
	if (write->flags & k_async_write_flush_flag)
		FlushFileBuffers(write->file.handle);
step_done:
	return finished;
}

// Queues a task that writes a buffer to a position in a file. The buffer must last until it is done.
// @retail 0x1a1050
long async_write_queue_task(
	s_file_handle file,
	void const *buffer,
	dword size,
	dword offset,
	s_file_write_flags flags,
	long category,
	long priority,
	dword *bytes_written,
	bool volatile *done)
{
	if (bytes_written)
		*bytes_written = 0;
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.write_position.file = file;
	task.write_position.buffer = buffer;
	task.write_position.size = size;
	task.write_position.offset = offset;
	task.write_position.bytes_written_out = bytes_written;
	task.write_position.flags = flags.bits;
	return async_task_submit(priority, &task, category, async_write_task_step, done);
}

/* Attempts one read or one write of a copy between two file offsets and returns 1 when the task ends.
   A failed seek skips the read or write.
   Reads and writes alternate. A short read ends the copy without writing that part of the buffer.
   A short write counts the bytes written and ends the copy. */
// @retail 0x1a1100
long __stdcall async_copy_range_task_step(s_async_task *task)
{
	long finished = false;
	s_copy_range_task *copy = &task->copy_range;
	dword step_bytes = g_async_file_max_read_bytes;

	// Both turns of a copy must agree on how many bytes belong to this step.
	if (g_async_file_max_write_bytes <= step_bytes)
		step_bytes = g_async_file_max_write_bytes;
	if (copy->size - copy->bytes_copied <= step_bytes)
		step_bytes = copy->size - copy->bytes_copied;

	if (!copy->writing)
	{
		DWORD bytes_read = 0;

		if (file_set_position_inline(copy->source.handle, copy->source_offset, 0))
		{
			bytes_read = ReadFile(copy->source.handle, (byte *)copy->buffer + copy->bytes_copied,
				step_bytes, &bytes_read, NULL) ? bytes_read : 0;
			copy->source_offset += bytes_read;
		}
		if (bytes_read < step_bytes)
			finished = true;
		copy->writing = true;
	}
	else
	{
		DWORD bytes_written = 0;

		if (file_set_position_inline(copy->destination.handle, copy->destination_offset, 0))
		{
			bytes_written = WriteFile(copy->destination.handle, (byte *)copy->buffer + copy->bytes_copied,
				step_bytes, &bytes_written, NULL) ? bytes_written : 0;
			copy->bytes_copied += bytes_written;
			copy->destination_offset += bytes_written;
		}
		if (copy->size == copy->bytes_copied || bytes_written < step_bytes)
			finished = true;
		copy->writing = false;
	}
	if (copy->bytes_copied_out)
		*copy->bytes_copied_out = copy->bytes_copied;
	return finished;
}

/* Queues a task that copies size bytes from an offset in one file to an offset in another through a buffer
   that holds all of them. */
// @retail 0x1a1210
long async_copy_range_queue_task(
	s_file_handle source,
	s_file_handle destination,
	void *buffer,
	dword size,
	dword source_offset,
	dword destination_offset,
	long category,
	long priority,
	dword *bytes_copied,
	bool volatile *done)
{
	if (bytes_copied)
		*bytes_copied = 0;
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.copy_range.source.handle = source.handle;
	task.copy_range.destination.handle = destination.handle;
	task.copy_range.buffer = buffer;
	task.copy_range.size = size;
	task.copy_range.source_offset = source_offset;
	task.copy_range.destination_offset = destination_offset;
	task.copy_range.bytes_copied_out = bytes_copied;
	return async_task_submit(priority, &task, category, async_copy_range_task_step, done);
}

// Sets the size of the task's file by moving to that position and ending the file there.
// @retail 0x1a12c0
long __stdcall async_set_file_size_callback(s_async_task *task)
{
	s_set_file_size_task *set = &task->set_file_size;
	bool success = file_seek_from_start(set->file.handle, set->size) != INVALID_SET_FILE_POINTER;

	if (success)
		success = SetEndOfFile(set->file.handle) != 0;
	if (set->success)
		*set->success = success;
	return _async_callback_complete;
}

// Queues a task that cuts or extends a file to a size and reports whether that worked.
// @retail 0x1a1310
long async_resize_queue_task(s_file_handle file, dword size, long category, long priority, bool *success, bool volatile *done)
{
	if (success)
		*success = false;
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.set_file_size.file = file;
	task.set_file_size.size = size;
	task.set_file_size.success = success;
	return async_task_submit(priority, &task, category, async_set_file_size_callback, done);
}

// Performs one step of loading a file into the caller's buffer and returns 1 when the task ends,
// including on failure. Returns 0 for another turn. Opens the file, gets its size and reads it on
// separate turns. Reports the full size even when only a prefix fits. The optional success output
// tells whether all three steps succeeded.
// @retail 0x1a13a0
long __stdcall async_read_entire_file_callback(s_async_task *task)
{
	s_read_entire_file_task *read = &task->read_entire_file;
	bool finished = false;
	bool success;

	if (read->file.handle == INVALID_HANDLE_VALUE)
	{
		read->file.handle = CreateFileA(read->path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		success = read->file.handle != INVALID_HANDLE_VALUE;
	}
	else if (read->size == NONE)
	{
		read->size = GetFileSize(read->file.handle, NULL);
		success = read->size != NONE;
		if (success && read->size_out)
			*read->size_out = read->size;
	}
	else
	{
		dword size = read->buffer_size;
		DWORD bytes_read;

		if (read->size <= size)
			size = read->size;
		success = ReadFile(read->file.handle, read->buffer, size, &bytes_read, NULL) && bytes_read == size;
		finished = true;
	}

	if (!success || finished)
	{
		if (read->file.handle != INVALID_HANDLE_VALUE)
			CloseHandle(read->file.handle);
		if (read->success)
			*read->success = success;
	}
	return finished || !success;
}

// Queues a task that reads as much of the file as fits in the buffer. The path and buffer must remain
// valid until completion. size receives the full file size as soon as it is known.
// @retail 0x1a1480
long async_load_whole_queue_task(
	char const *path,
	void *buffer,
	dword buffer_size,
	long category,
	long priority,
	dword volatile *size,
	bool *success,
	bool volatile *done)
{
	if (success)
		*success = false;
	if (size)
		*size = 0;
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.read_entire_file.path = path;
	task.read_entire_file.buffer = buffer;
	task.read_entire_file.buffer_size = buffer_size;
	task.read_entire_file.size_out = size;
	task.read_entire_file.success = success;
	task.read_entire_file.file.handle = INVALID_HANDLE_VALUE;
	task.read_entire_file.size = NONE;
	return async_task_submit(priority, &task, category, async_read_entire_file_callback, done);
}

// Closes the task's file.
// @retail 0x1a1530
long __stdcall async_close_file_callback(s_async_task *task)
{
	CloseHandle(task->file.file.handle);
	return _async_callback_complete;
}

// Queues a task that closes the file.
// @retail 0x1a1550
long async_close_queue_task(s_file_handle file, long category, long priority, bool volatile *done)
{
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.file.file = file;
	return async_task_submit(priority, &task, category, async_close_file_callback, done);
}

// Stores the low 32 bits of the file size in bytes, or NONE on failure.
// @retail 0x1a15d0
long __stdcall async_get_file_size_callback(s_async_task *task)
{
	*task->file.size_out = GetFileSize(task->file.file.handle, NULL);
	return _async_callback_complete;
}

// Queues a task that stores the size of the file in bytes, or NONE on failure. Until then size holds zero.
// @retail 0x1a15f0
long async_size_queue_task(s_file_handle file, long category, long priority, dword *size, bool volatile *done)
{
	s_async_task task;

	*size = 0;
	memset(&task, 0, sizeof(task));
	task.file.file = file;
	task.file.size_out = size;
	return async_task_submit(priority, &task, category, async_get_file_size_callback, done);
}

// Requests a flush of the task's file and reports completion even if the flush fails.
// @retail 0x1a1680
long __stdcall async_flush_file_callback(s_async_task *task)
{
	FlushFileBuffers(task->file.file.handle);
	return _async_callback_complete;
}

// Queues a task that writes what is still buffered for a file to disk.
// @retail 0x1a16a0
long async_flush_queue_task(s_file_handle file, long category, long priority, bool volatile *done)
{
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.file.file = file;
	return async_task_submit(priority, &task, category, async_flush_file_callback, done);
}

// Requests a flush of the file and waits for the worker to finish the request. It reports no flush errors.
// @retail 0x1a0af0
void async_flush_file_blocking(s_file_handle file, long category)
{
	bool volatile done = false;

	async_flush_queue_task(file, category, k_async_priority_waited_for, &done);
	async_wait_until_done(&done, false);
}

/* Decides whether a new task goes ahead of a queued task. Higher priority wins. On a tie, reads queued by
   async_read_queue_task come first. Between two such reads, the queued one wins unless state holds the file
   handle and offset of a previous read. Then the smaller unsigned difference from the last read compared
   wins, first by file handle and then by offset. A read behind the last one counts as far away. */
// @retail 0x1a1720
bool async_task_should_run_before(
	s_async_insert_state *state,
	async_work_callback callback,
	s_async_task const *task,
	long priority,
	async_work_callback other_callback,
	s_async_task const *other_task,
	long other_priority)
{
	bool result = false;

	if (priority > other_priority)
	{
		result = true;
	}
	else if (priority < other_priority)
	{
		result = false;
	}
	else if (callback == async_read_task_step && other_callback != async_read_task_step)
	{
		result = true;
	}
	else if (callback != async_read_task_step && other_callback == async_read_task_step)
	{
		result = false;
	}
	else if (callback == async_read_task_step && other_callback == async_read_task_step)
	{
		if (!state->valid)
		{
			result = false;
		}
		else if ((dword)task->read_position.file.handle - state->file < (dword)other_task->read_position.file.handle - state->file)
		{
			result = true;
		}
		else if ((dword)task->read_position.file.handle - state->file > (dword)other_task->read_position.file.handle - state->file)
		{
			result = false;
		}
		else
		{
			result = task->read_position.offset - state->offset < other_task->read_position.offset - state->offset;
		}
	}

	// If insertion continues, measure both candidates from this read on the next comparison.
	if (other_callback == async_read_task_step)
	{
		state->file = (dword)other_task->read_position.file.handle;
		state->offset = other_task->read_position.offset;
		state->valid = true;
	}
	return result;
}

// Opens or creates the file named by the file reference and waits for the worker to finish.
// The worker uses the path on this function's stack.
// @retail 0x1a0a70
void async_create_file_blocking(s_file_location const *reference, dword access_flags, long disposition, dword file_flags,
	long category, s_file_handle *file)
{
	char path[k_file_path_capacity];
	bool volatile done;

	file_reference_get_path(reference, path);
	async_open_queue_task(path, access_flags, disposition, file_flags, category, k_async_priority_waited_for, file, &done);
	async_wait_until_done(&done, false);
}
