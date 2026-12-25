// @flags /O2 /arch:SSE /Gr
/* The file operations of the asynchronous task queue (async.cpp): open, read, write, copy, resize, size,
   flush and close. Each one is a task callback and the function that queues it. A callback returns 1 when
   it has finished and 0 to be called again, so that long transfers go in steps and leave room for more
   urgent tasks. */

#include "base_definitions.h"
#include "async.h"
#include <xtl.h>
#include <string.h>
#include "async_file_tasks.h"
#include "string_append.h"
#include "file_reference_path.h"

#define k_async_access_read_flag 1
#define k_async_access_write_flag 2

#define k_async_file_no_buffering_flag 1
#define k_async_file_random_access_flag 2
#define k_async_file_sequential_scan_flag 4

#define k_async_write_flush_flag 1

enum
{
	k_async_file_default_step_bytes = 0x40000,
	k_async_file_path_size = 256,
	k_async_copy_buffer_size = 0x10000,

	_async_callback_continue = 0,
	_async_callback_complete = 1
};

enum
{
	_async_disposition_open_existing = 0,
	_async_disposition_create_always = 1,
	_async_disposition_create_new = 2,
	_async_disposition_open_always = 3,
	_async_disposition_open_always_create_path = 4,
	_async_disposition_truncate_existing = 5
};

enum
{
	_async_copy_seek_source = 0,
	_async_copy_seek_destination = 1,
	_async_copy_read = 2,
	_async_copy_write = 3,
	_async_copy_done = 4
};

/* These limits apply to each step of a positioned read, write or copy. */
dword g_async_file_max_read_bytes = k_async_file_default_step_bytes;
dword g_async_file_max_write_bytes = k_async_file_default_step_bytes;

static inline void csstrncpy(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

static inline bool file_set_position_inline(HANDLE file, long offset, LONG high)
{
	return SetFilePointer(file, offset, &high, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
}

/* Cuts the next part of a string off at a delimiter and returns it, or null at the end. next gets the rest
   of the string. */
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

// Moves the read and write position of a file to an offset from its start.
// @retail 0x1a08d0
DWORD file_seek_from_start(HANDLE file, long offset)
{
	LONG high = 0;

	return SetFilePointer(file, offset, &high, FILE_BEGIN);
}

// If the first open fails and create_path is set, tries to create the directories and opens the file again.
// @retail 0x1a08f0
long __stdcall async_open_task_run(s_async_task *task)
{
	s_create_file_task *create = &task->create_file;

	create->file->handle = CreateFileA(create->path, create->access, create->share_mode, NULL, create->creation_disposition, create->flags, NULL);
	if (create->file->handle == INVALID_HANDLE_VALUE && create->create_path)
	{
		char directory[k_async_file_path_size];
		char path[k_async_file_path_size];
		char *next;
		char *token;

		directory[0] = 0;
		csstrncpy(path, create->path, sizeof(path));
		token = string_next_token(path, "\\", &next);
		csstrncpy(directory, "", sizeof(directory));
		while (token)
		{
			string_append_suffix(directory, token);
			token = string_next_token(next, "\\", &next);
			if (token)
				CreateDirectoryA(directory, NULL);
			string_append_suffix(directory, "\\");
		}
		create->file->handle = CreateFileA(create->path, create->access, create->share_mode, NULL, create->creation_disposition, create->flags, NULL);
	}
	return _async_callback_complete;
}

long async_open_queue_task(char const *path, dword access_flags, long disposition, dword file_flags, long category, long priority, s_file_handle *file, bool volatile *done);

/* The path must remain valid until completion. Access bits 0 and 1 request read and write access.
   Without write access, other readers can share the file. */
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

	switch (disposition)
	{
	case _async_disposition_open_existing:
		creation_disposition = OPEN_EXISTING;
		break;
	case _async_disposition_create_always:
		creation_disposition = CREATE_ALWAYS;
		break;
	case _async_disposition_create_new:
		creation_disposition = CREATE_NEW;
		break;
	case _async_disposition_open_always:
	case _async_disposition_open_always_create_path:
		creation_disposition = OPEN_ALWAYS;
		break;
	case _async_disposition_truncate_existing:
		creation_disposition = TRUNCATE_EXISTING;
		break;
	default:
		__assume(0);
	}

	if (disposition == _async_disposition_open_always_create_path)
		create_path = true;

	if (access_flags & k_async_access_read_flag)
		access = GENERIC_READ;
	if (access_flags & k_async_access_write_flag)
		access |= GENERIC_WRITE;
	else
		share_mode = FILE_SHARE_READ;

	if (file_flags & k_async_file_no_buffering_flag)
		flags = FILE_FLAG_NO_BUFFERING;
	if (file_flags & k_async_file_random_access_flag)
		flags |= FILE_FLAG_RANDOM_ACCESS;
	else if (file_flags & k_async_file_sequential_scan_flag)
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

/* Seeks both files to the start in separate steps, recording the source size. Alternates 64 KB reads
   and writes, including a final write of the bytes from a short read. The destination is not truncated. */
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

/* Copies a whole file into another at priority 6 and waits until it is done. False if it fails. The
   pragmas are there to match the original's code. */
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
		async_task_submit(6, &task, category, async_copy_file_callback, &done);
		if (!done)
		{
			while (!done)
				SwitchToThread();
		}
	}
	return success;
}
#pragma inline_depth(255)

// Reports cumulative bytes after each read. A failed seek or short read also ends the task.
// @retail 0x1a0e70
long __stdcall async_read_task_step(s_async_task *task)
{
	s_read_position_task *read = &task->read_position;
	dword size = g_async_file_max_read_bytes;

	if (read->size - read->bytes_read <= size)
		size = read->size - read->bytes_read;
	DWORD bytes_this_step = 0;
	if (file_seek_from_start(read->file.handle, read->offset) != INVALID_SET_FILE_POINTER)
	{
		ReadFile(read->file.handle, (byte *)read->buffer + read->bytes_read, size, &bytes_this_step, NULL);
		read->bytes_read += bytes_this_step;
		read->offset += bytes_this_step;
		if (read->bytes_read_out)
			*read->bytes_read_out = read->bytes_read;
	}
	if (read->size == read->bytes_read || bytes_this_step < size)
		return _async_callback_complete;
	return _async_callback_continue;
}

// The caller supplies the buffer and can track progress through bytes_read until done is set.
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

/* Writes the next part of a write task's buffer to its file and flushes the file at the end if asked. A write
   that comes back short also ends the task. */
// @retail 0x1a0fb0
long __stdcall async_write_task_step(s_async_task *task)
{
	long finished = _async_callback_continue;
	s_write_position_task *write = &task->write_position;
	DWORD bytes_written = NONE;

	if (file_seek_from_start(write->file.handle, write->offset) != INVALID_SET_FILE_POINTER)
	{
		dword size = g_async_file_max_write_bytes;

		if (write->size - write->bytes_written <= size)
			size = write->size - write->bytes_written;
		WriteFile(write->file.handle, (byte const *)write->buffer + write->bytes_written, size, &bytes_written, NULL);
		write->bytes_written += bytes_written;
		write->offset += bytes_written;
		if (write->size != write->bytes_written && bytes_written >= size)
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

/* Alternates reads and writes. A short read ends the copy without writing that part of the buffer.
   A short write counts the bytes written and ends the copy. */
// @retail 0x1a1100
long __stdcall async_copy_position_callback(s_async_task *task)
{
	long finished = false;
	s_copy_position_task *copy = &task->copy_position;
	dword size = g_async_file_max_read_bytes;

	if (g_async_file_max_write_bytes <= size)
		size = g_async_file_max_write_bytes;
	if (copy->size - copy->bytes_copied <= size)
		size = copy->size - copy->bytes_copied;

	if (!copy->writing)
	{
		DWORD bytes_read = 0;

		if (file_set_position_inline(copy->source.handle, copy->source_offset, 0))
		{
			bytes_read = ReadFile(copy->source.handle, (byte *)copy->buffer + copy->bytes_copied, size, &bytes_read, NULL) ? bytes_read : 0;
			copy->source_offset += bytes_read;
		}
		if (bytes_read < size)
			finished = true;
		copy->writing = true;
	}
	else
	{
		DWORD bytes_written = 0;

		if (file_set_position_inline(copy->destination.handle, copy->destination_offset, 0))
		{
			bytes_written = WriteFile(copy->destination.handle, (byte *)copy->buffer + copy->bytes_copied, size, &bytes_written, NULL) ? bytes_written : 0;
			copy->bytes_copied += bytes_written;
			copy->destination_offset += bytes_written;
		}
		if (copy->size == copy->bytes_copied || bytes_written < size)
			finished = true;
		copy->writing = false;
	}
	if (copy->bytes_copied_out)
		*copy->bytes_copied_out = copy->bytes_copied;
	return finished;
}

/* Queues a task that copies a number of bytes from a position in one file to a position in another through
   a buffer that holds all of them. */
// @retail 0x1a1210
long async_copy_position(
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

	task.copy_position.source.handle = source.handle;
	task.copy_position.destination.handle = destination.handle;
	task.copy_position.buffer = buffer;
	task.copy_position.size = size;
	task.copy_position.source_offset = source_offset;
	task.copy_position.destination_offset = destination_offset;
	task.copy_position.bytes_copied_out = bytes_copied;
	return async_task_submit(priority, &task, category, async_copy_position_callback, done);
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

/* One step of loading a whole file: open it, find its size, then read it and close it. A file larger than the
   buffer is read as far as the buffer goes. */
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

// The path and buffer must remain valid until completion. The size output gives the full file size.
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

// @retail 0x1a1530
long __stdcall async_close_file_callback(s_async_task *task)
{
	CloseHandle(task->file.file.handle);
	return _async_callback_complete;
}

// @retail 0x1a1550
long async_close_queue_task(s_file_handle file, long category, long priority, bool volatile *done)
{
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.file.file = file;
	return async_task_submit(priority, &task, category, async_close_file_callback, done);
}

// @retail 0x1a15d0
long __stdcall async_get_file_size_callback(s_async_task *task)
{
	*task->file.size_out = GetFileSize(task->file.file.handle, NULL);
	return _async_callback_complete;
}

// Clears the size before queuing the request. The worker stores the file size or the error value.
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

// @retail 0x1a1680
long __stdcall async_flush_file_callback(s_async_task *task)
{
	FlushFileBuffers(task->file.file.handle);
	return _async_callback_complete;
}

// Queues a task that writes what is still buffered for a file to disk.
// @retail 0x1a16a0
long async_flush_file(s_file_handle file, long category, long priority, bool volatile *done)
{
	s_async_task task;

	memset(&task, 0, sizeof(task));

	task.file.file = file;
	return async_task_submit(priority, &task, category, async_flush_file_callback, done);
}

// Flushes a file at priority 6 and waits until it is done.
// @retail 0x1a0af0
void async_flush_file_blocking(s_file_handle file, long category)
{
	bool volatile done = false;

	async_flush_file(file, category, 6, &done);
	async_wait_until_done(&done, false);
}

/* Higher priority wins. At equal priority, positioned reads precede other tasks. The first such read
   compared stays ahead of a new read. Later comparisons use unsigned differences in file handle and
   then offset from the last read compared, so both differences wrap around. */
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

	if (other_callback == async_read_task_step)
	{
		state->file = (dword)other_task->read_position.file.handle;
		state->offset = other_task->read_position.offset;
		state->valid = true;
	}
	return result;
}

// Opens or creates the file of a file reference at priority 6 and waits until it is done.
// @retail 0x1a0a70
void async_create_file_blocking(s_file_location const *reference, dword access_flags, long disposition, dword file_flags, long category, s_file_handle *file)
{
	char path[k_async_file_path_size];
	bool volatile done;

	file_reference_get_path(reference, path);
	async_open_queue_task(path, access_flags, disposition, file_flags, category, 6, file, &done);
	async_wait_until_done(&done, false);
}
