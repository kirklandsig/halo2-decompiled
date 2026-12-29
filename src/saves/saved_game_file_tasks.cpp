// @flags /O2 /arch:SSE /Gr
/* Background tasks read and write signed saves. The worker thread calls a task's work function until it returns
   _save_work_finished.
   The main save is the data file of a profile, game variant or playlist. saved_game_file_read_work reads it and
   saved_game_file_write_work writes it. For a new name, the write first goes through the rename copy, the steps of
   saved_game_file_copy_update. They create a directory and copy the auxiliary file if it opens.
   A profile's auxiliary file, "auxilary.bin" (misspelled on disk too), holds campaign state.
   signed_file_read_work and signed_file_write_work handle it, one step per turn.
   Reads compute a signature from the expected data, compare it with the signature that follows and ignore
   trailing bytes. This file also defines the worker's scratch buffer, g_async_scratch_buffer. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "saved_game_file_tasks.h"
#include "async.h"
#include "language.h"
#include "saved_game_storage.h"
#include "saved_game_file_names.h"
#include "string_append.h"
#include "string_format.h"
#include "input_gamepads.h"
#include "files.h"
#include "saved_game_locations.h"
#include "file_search.h"
#include "value_limits.h"
#include "port_differences.h"

/* The path of a save's directory alone, as it stands at the start of a location. A rename keeps the old one in this
   form. */
struct s_saved_game_directory
{
	char path[k_saved_game_directory_capacity];
};

/* The steps of a write, in s_saved_game_file::copy_state. Only a rename starts before the last one.
   For a variant, it writes the image before it opens the auxiliary file. */
enum
{
	_saved_game_file_copy_create = 0,
	_saved_game_file_copy_open,
	_saved_game_file_copy_read,
	_saved_game_file_copy_write,
	_saved_game_file_copy_write_image,  /* the dashboard's picture for a variant, SaveImage.xbx */
	_saved_game_file_copy_commit,
	_saved_game_file_copy_done
};

// The save that a task writes and, for a rename, the state of the copy. It lies in the task's path buffer.
// A rename keeps the old directory in old_directory when location.directory changes to the new one.
struct s_saved_game_file
{
	long file_index;
	s_saved_game_file_location location;
	wchar_t display_name[k_saved_game_name_length + 1];  /* the new name, empty without a rename */
	s_saved_game_directory old_directory;  /* empty without a rename */
	bool is_rename;
	byte unused_after_is_rename;
	bool temporary;  /* sends the write to t:\blam, but nothing sets it */
	byte unused_after_temporary[3];
	bool *lock_free;  /* The worker sets this flag to true to release the rename lock. */
	/* The auxiliary file in the old and the new directory, and the progress of its copy in bytes. */
	HANDLE source;
	HANDLE destination;
	void *buffer;  /* holds k_saved_game_copy_chunk_size bytes */
	dword size;
	dword read_offset;
	dword write_offset;
	long copy_state;
};

CHECK_SIZE(s_saved_game_file, 0xa0);
CHECK_OFFSET(s_saved_game_file, lock_free, 0x80);

/* What a task that reads or writes the main save gets from the function that queues it. */
struct s_saved_game_file_parameters
{
	void *buffer;
	dword size;
	bool non_roamable;  /* If true, the signature is valid only on this console. */
	s_saved_game_file_task *task;
};

/* A progress below zero hides the bar on the progress screen. */
#define k_saved_game_progress_hidden -1.0f

// The priority of all tasks here and the answers a task gives the worker, the thread that runs tasks.
// The worker calls a pending task again even when the previous step did no I/O.
// Each job receives its parameters as untyped bytes in parameters_view.
enum
{
	k_saved_game_file_priority = 2,
	_save_work_pending = 0,
	_save_work_finished = 1
};

// Writes the root path of the drive that holds the save, or an empty string if the drive has no letter,
// as when a memory unit was removed. root holds k_drive_root_capacity bytes.
inline void saved_game_file_get_root(const s_saved_game_file *file, char *root)
{
	char drive_letter;
	if (memory_unit_get_drive_letter(SAVED_GAME_INDEX_UNIT(file->file_index), &drive_letter))
	{
		string_format_bounded(root, k_drive_root_capacity, "%c:\\", drive_letter);
	}
	else
	{
		root[0] = 0;
	}
}

void saved_game_file_read(s_file_location *file, void *buffer, dword size, bool non_roamable,
	s_saved_game_file_task *task);
void saved_game_file_write(s_file_location *file, void *buffer, dword size, bool non_roamable,
	s_saved_game_file_task *task);

// Copies the string into destination and returns destination. Truncates the string to fit and always ends
// the copy with a zero. size counts the zero and must be at least one.
inline char *string_copy_bounded(char *destination, const char *source, dword size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// Prepares a file reference that names no file yet.
inline void file_ref_clear(s_file_location *file)
{
	memset(file, 0, sizeof(*file));
	file->signature = FILE_REFERENCE_SIGNATURE;
	file->location = NONE;
}

// Appends a path or name, replacing any existing file name and truncating to fit.
inline void file_ref_set_name(s_file_location *file, const char *name)
{
	if (file->flags & _file_reference_flag_is_file)
	{
		file_path_string_cut_last_part(file->path);
	}
	file_path_append_name(file->path, name);
	file->flags |= (long)_file_reference_flag_is_file;
}

// Prepares a reference to the file with this path.
inline void file_ref_initialize_path(s_file_location *file, const char *path)
{
	file_ref_clear(file);
	file_ref_set_name(file, path);
}

// Writes size bytes at the file's current position and returns true only if it writes them all.
inline bool file_ref_write_buffer(s_file_location *file, dword size, const void *buffer)
{
	return file_ref_write(file, size, buffer);
}

// Reads size bytes at the current position and returns true only for a full read.
// Only silent preserves errors for the caller, including ERROR_HANDLE_EOF on a short read.
inline bool file_ref_read_buffer(s_file_location *file, dword size, bool silent, void *buffer)
{
	return file_ref_read(file, size, buffer, silent);
}

// Closes the file and returns whether that worked. A failure leaves the handle set and clears the system error.
inline bool file_ref_close_and_reset(s_file_location *file)
{
	bool success = false;
	if (CloseHandle(file->handle))
	{
		file->handle = 0;
		file->position = 0;
		success = true;
	}
	else
	{
		GetLastError();
		SetLastError(0);
	}
	return success;
}

// Reads the main save in one turn and checks its signature. The save task in parameters->task
// supplies the path and receives the result. The worker gets _save_work_finished even on failure.
// @retail 0x2accd0
PRIVATE long __stdcall saved_game_file_read_work(s_async_task *task, void *parameters_view, long parameters_size)
{
	s_saved_game_file_parameters *parameters = (s_saved_game_file_parameters *)parameters_view;
	s_file_location file;

	parameters->task->succeeded = false;
	parameters->task->error = _saved_game_error_failed;
	file_ref_initialize_path(&file, parameters->task->path);
	saved_game_file_read(&file, parameters->buffer, parameters->size, parameters->non_roamable, parameters->task);
	return _save_work_finished;
}

// Returns true if it queues a read of size bytes and the following signature check.
// The task reports the result. Its path holds k_saved_game_path_capacity bytes including the terminator.
// @retail 0x2acd60
bool saved_game_file_read_begin(void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task,
	const char *path)
{
	s_saved_game_file_parameters parameters;

	parameters.buffer = buffer;
	char *task_path = task->path;
	task->is_cancellation_requested = false;
	parameters.size = size;
	parameters.non_roamable = non_roamable;
	parameters.task = task;
	task->succeeded = false;
	task->progress = k_saved_game_progress_hidden;
	string_copy_bounded(task_path, path, sizeof(task->path));
	return async_task_add_work(saved_game_file_read_work, sizeof(parameters), &parameters,
		k_saved_game_file_priority, &task->done) != NONE;
}

bool saved_game_file_copy_update(s_saved_game_file *file, long *error);
void saved_game_file_get_path(const s_saved_game_file *file, char *path);

/* Returns the file record of a write task. It lies in the space that a read uses for the path. */
inline s_saved_game_file *saved_game_file_task_get_file(s_saved_game_file_task *task)
{
	return (s_saved_game_file *)task->path;
}

// Advances any rename copy and writes the main save once the copy is complete.
// A copy error ends the job with _saved_game_error_none even though the success flag stays false.
// @retail 0x2acde0
PRIVATE long __stdcall saved_game_file_write_work(s_async_task *task, void *parameters_view, long parameters_size)
{
	s_saved_game_file_parameters *parameters = (s_saved_game_file_parameters *)parameters_view;
	s_saved_game_file *file = saved_game_file_task_get_file(parameters->task);
	long work_status = _save_work_pending;
	long error;

	if (saved_game_file_copy_update(file, &error))
	{
		work_status = _save_work_finished;
		if (error == _saved_game_error_none)
		{
			char path[k_saved_game_path_capacity];
			s_file_location save_file;

			parameters->task->error = _saved_game_error_failed;
			path[0] = 0;
			saved_game_file_get_path(file, path);
			file_ref_clear(&save_file);
			file_ref_set_name(&save_file, path);
			saved_game_file_write(&save_file, parameters->buffer, parameters->size, parameters->non_roamable, parameters->task);
		}
	}
	else if (error != _saved_game_error_none)
	{
		work_status = _save_work_finished;
		parameters->task->error = _saved_game_error_none;
	}
	return work_status;
}

// Returns true if it queues a write of size bytes to the save whose file record lies in task->path.
// For a rename, the worker completes the copy before it writes the main save.
// @retail 0x2acee0
bool saved_game_file_write_begin(void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task)
{
	s_saved_game_file_parameters parameters;

	parameters.buffer = buffer;
	parameters.size = size;
	parameters.non_roamable = non_roamable;
	parameters.task = task;
	task->is_cancellation_requested = false;
	task->succeeded = false;
	task->progress = k_saved_game_progress_hidden;
	return async_task_add_work(saved_game_file_write_work, sizeof(parameters), &parameters,
		k_saved_game_file_priority, &task->done) != NONE;
}

// Fills in and returns the file record for a write under the same name. The record starts at the last step, so
// the write task skips the copy and uses the existing location.
// @retail 0x2acf40
s_saved_game_file *saved_game_file_new(s_saved_game_file *file, long file_index,
	const s_saved_game_file_location *location)
{
	file->file_index = file_index;
	s_saved_game_file_location *file_location = &file->location;
	file_location->directory[0] = 0;
	file_location->display_name[0] = 0;
	wchar_t *display_name = file->display_name;
	*display_name = 0;
	file->old_directory.path[0] = 0;
	file->is_rename = false;
	file->temporary = false;
	file->lock_free = NULL;
	file->buffer = NULL;
	file->copy_state = _saved_game_file_copy_done;
	*file_location = *location;
	return file;
}

// Copies up to k_saved_game_name_length characters of a display name and a terminator.
__forceinline void saved_game_file_copy_display_name(wchar_t *destination, wchar_t const *source)
{
	wcsncpy(destination, source, k_saved_game_name_length);
	destination[k_saved_game_name_length] = 0;
}

// Fills in and returns the file record for a rename. The record starts at the first step of the copy and keeps
// the old directory apart, since the location changes to the new directory.
// @retail 0x2acf80
s_saved_game_file *saved_game_file_new_for_rename(s_saved_game_file *file, long file_index, const wchar_t *display_name,
	const s_saved_game_file_location *location, void *copy_buffer, bool *lock_free)
{
	// Taking the address keeps the argument on the stack, to match the original's code.
	const s_saved_game_file_location *const *location_reference = &location;
	file->file_index = file_index;
	s_saved_game_file_location *file_location = &file->location;
	memset(file_location->directory, 0, sizeof(file_location->directory[0]));
	memset(file_location->display_name, 0, sizeof(file_location->display_name[0]));
	saved_game_file_copy_display_name(file->display_name, display_name);
	// The assignment of a record copies the whole buffer with the original's loop. A memcpy makes another one.
	file->old_directory = *(const s_saved_game_directory *)(*location_reference)->directory;
	file->lock_free = lock_free;
	file->temporary = false;
	file->source = INVALID_HANDLE_VALUE;
	file->destination = INVALID_HANDLE_VALUE;
	file->size = NONE;
	file->read_offset = 0;
	file->write_offset = 0;
	file->copy_state = _saved_game_file_copy_create;
	file->is_rename = true;
	file->buffer = copy_buffer;
	*file_location = **location_reference;
	return file;
}

// Returns true if it creates a save under the full name on the file's drive and writes its directory to path.
// Returns false if the name is taken or creation fails.
__forceinline bool saved_game_file_create_directory(const s_saved_game_file *file, const wchar_t *name, char *path)
{
	char root[k_drive_root_capacity];

	saved_game_file_get_root(file, root);
	return XCreateSaveGame(root, name, CREATE_NEW, k_saved_game_no_flags, path, k_saved_game_path_capacity) == ERROR_SUCCESS;
}

// Returns true if it creates the new directory and reserves space for the main save's data.
// The reservation excludes the signature. On success it records the directory in the file's location
// before the worker copies the auxiliary file.
// @retail 0x2ad020
bool saved_game_file_copy_create(s_saved_game_file *file)
{
	bool result = false;
	long type = SAVED_GAME_INDEX_TYPE(file->file_index);
	long language = get_current_language();
	char path[k_saved_game_path_capacity] = { 0 };
	wchar_t name[k_saved_game_full_name_capacity];
	char file_path[k_saved_game_path_capacity];
	s_saved_game_directory new_directory;
	s_file_location save_file;

	name[0] = 0;
	saved_game_format_display_name(type, name, file->display_name, language);
	if (saved_game_file_create_directory(file, name, path))
	{
		dword error;

		file_path[0] = 0;
		string_copy_bounded(new_directory.path, path, sizeof(new_directory.path));
		string_copy_bounded(file_path, new_directory.path, sizeof(file_path));
		string_append_suffix(file_path, saved_game_type_get_storage_name(type));
		file_ref_initialize_path(&save_file, file_path);
		if (file_ref_create_on_disk(&save_file) && file_ref_open(&save_file, _file_open_flag_write, &error))
		{
			if (file_ref_truncate(&save_file, saved_game_type_size_bytes(type)))
			{
				memcpy(file->location.directory, new_directory.path, sizeof(new_directory.path));
				result = true;
			}
			file_ref_close(&save_file);
		}
	}
	return result;
}

// Reads the next chunk of the auxiliary file into the copy buffer and returns true if it reads the whole chunk.
// A chunk holds up to 128 KiB. A short read or an error returns false and leaves the read offset unchanged.
// @retail 0x2ad380
bool file_copy_read_chunk(s_saved_game_file *copy)
{
	bool result = false;
	dword offset = copy->read_offset;
	dword remaining = copy->size - offset;
	dword size = remaining < k_saved_game_copy_chunk_size ? remaining : k_saved_game_copy_chunk_size;
	dword bytes;

	if (SetFilePointer(copy->source, offset, NULL, FILE_BEGIN) == copy->read_offset)
	{
		if (ReadFile(copy->source, copy->buffer, size, &bytes, NULL) && size == bytes)
		{
			result = true;
			copy->read_offset += bytes;
		}
	}
	return result;
}

// Writes the buffered chunk to the new auxiliary file and returns true if it writes the whole chunk.
// A short write or an error returns false and leaves the write offset unchanged.
// @retail 0x2ad400
bool file_copy_write_chunk(s_saved_game_file *copy)
{
	bool result = false;
	dword offset = copy->write_offset;
	dword remaining = copy->size - offset;
	dword size = remaining < k_saved_game_copy_chunk_size ? remaining : k_saved_game_copy_chunk_size;
	dword bytes;

	if (SetFilePointer(copy->destination, offset, NULL, FILE_BEGIN) == copy->write_offset)
	{
		if (WriteFile(copy->destination, copy->buffer, size, &bytes, NULL) && size == bytes)
		{
			result = true;
			copy->write_offset += bytes;
		}
	}
	return result;
}

// Opens the auxiliary file and creates a destination of the same size. Returns true with *source_opened
// set if both are ready, or cleared if the source fails to open, whether or not it exists.
// Any later failure closes the open handles, leaves *source_opened unchanged and returns false.
// @retail 0x2ad220
bool file_copy_open(s_saved_game_file *copy, bool *source_opened)
{
	bool result = false;
	char source_path[k_saved_game_path_capacity];
	char destination_path[k_saved_game_path_capacity];

	string_copy_bounded(source_path, copy->old_directory.path, sizeof(source_path));
	string_append_suffix(source_path, "auxilary.bin");
	copy->source = CreateFileA(source_path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (copy->source == INVALID_HANDLE_VALUE)
	{
		*source_opened = false;
		result = true;
		goto done;
	}

	string_copy_bounded(destination_path, copy->location.directory, sizeof(destination_path));
	string_append_suffix(destination_path, "auxilary.bin");
	copy->destination = CreateFileA(destination_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN,
		NULL);
	if (copy->destination != INVALID_HANDLE_VALUE)
	{
		copy->size = GetFileSize(copy->source, NULL);
		if (copy->size != INVALID_FILE_SIZE)
		{
			// The game ignores the return value and checks only GetLastError() for a seek error.
			SetFilePointer(copy->destination, copy->size, NULL, FILE_BEGIN);
			if (GetLastError() == ERROR_SUCCESS && SetEndOfFile(copy->destination))
			{
				*source_opened = true;
				result = true;
				goto done;
			}
		}
	}

	if (copy->source != INVALID_HANDLE_VALUE)
	{
		CloseHandle(copy->source);
		copy->source = INVALID_HANDLE_VALUE;
	}
	if (copy->destination != INVALID_HANDLE_VALUE)
	{
		CloseHandle(copy->destination);
		copy->destination = INVALID_HANDLE_VALUE;
	}
done:
	return result;
}

// Finishes the rename copy and releases the file lock.
// On success it tries to delete the old save and update the catalog before the main write.
// On failure it tries to delete the save under the proposed name. It ignores the deletion and update results.
// @retail 0x2ad480
void saved_game_file_copy_finish(s_saved_game_file *file, bool succeeded)
{
	long type = SAVED_GAME_INDEX_TYPE(file->file_index);
	char root[k_drive_root_capacity];
	s_saved_game_name name;

	saved_game_file_get_root(file, root);
	name.text[0] = 0;
	if (succeeded)
	{
		name.fill(type, file->location.display_name, file->location.language);
		XDeleteSaveGame(root, name.text);
		saved_game_file_copy_display_name(file->location.display_name, file->display_name);
		// The old prefix may use another language. Record the current language even without a type prefix.
		char *language = &file->location.language;
		*language = (char)get_current_language();
		saved_game_file_set_location(file->file_index, &file->location);
	}
	else
	{
		name.fill(type, file->display_name, get_current_language());
		XDeleteSaveGame(root, name.text);
	}
	*file->lock_free = true;
}

// Tries to close both auxiliary files. As in the original, tests the destination against zero instead of
// INVALID_HANDLE_VALUE. Both close attempts reset the source field and leave the destination field unchanged.
// @retail 0x2ad5b0
void file_copy_close(s_saved_game_file *copy)
{
	if (copy->source != INVALID_HANDLE_VALUE)
	{
		CloseHandle(copy->source);
		copy->source = INVALID_HANDLE_VALUE;
	}
	if (copy->destination)
	{
		CloseHandle(copy->destination);
		copy->source = INVALID_HANDLE_VALUE;
	}
}

// Advances the rename copy by one step and returns true when the main save can be written.
// False with no error asks the worker for another turn. An error ends the copy and releases the lock.
// @retail 0x2ad5f0
bool saved_game_file_copy_update(s_saved_game_file *file, long *error)
{
	bool result = false;
	bool source_opened;
	long type;

	*error = _saved_game_error_none;
	switch (file->copy_state)
	{
	// Reserve the main file and install the save image for variants before opening the auxiliary file.
	case _saved_game_file_copy_create:
		if (saved_game_file_copy_create(file))
			file->copy_state = _saved_game_file_copy_write_image;
		else
			*error = _saved_game_error_no_space;
		break;

	case _saved_game_file_copy_write_image:
		type = SAVED_GAME_INDEX_TYPE(file->file_index);
		if (saved_game_file_write_save_image(type, &file->location))
			file->copy_state = _saved_game_file_copy_open;
		else
			*error = _saved_game_error_no_space;
		break;

	// Skip the copy and commit on the next turn if the old auxiliary file fails to open.
	case _saved_game_file_copy_open:
		source_opened = false;
		if (file_copy_open(file, &source_opened))
		{
			if (source_opened)
			{
				file->read_offset = 0;
				file->write_offset = 0;
				file->copy_state = _saved_game_file_copy_read;
			}
			else
			{
				file->copy_state = _saved_game_file_copy_commit;
			}
		}
		else
		{
			*error = _saved_game_error_no_space;
		}
		break;

	// Alternate reads and writes so each turn transfers at most one chunk.
	case _saved_game_file_copy_read:
		if (file_copy_read_chunk(file))
			file->copy_state = _saved_game_file_copy_write;
		else
			*error = _saved_game_error_failed;
		break;

	case _saved_game_file_copy_write:
		if (file_copy_write_chunk(file))
		{
			if (file->size > file->write_offset)
			{
				file->copy_state = _saved_game_file_copy_read;
			}
			else
			{
				file_copy_close(file);
				file->copy_state = _saved_game_file_copy_commit;
			}
		}
		else
		{
			*error = _saved_game_error_failed;
		}
		break;

	// Release the lock now and report completion to the main save writer next turn even if cleanup fails.
	case _saved_game_file_copy_commit:
		saved_game_file_copy_finish(file, true);
		file->copy_state = _saved_game_file_copy_done;
		break;

	case _saved_game_file_copy_done:
		result = true;
		break;
	}

	// Cleanup tries to delete the proposed name even if directory creation itself failed.
	if (*error != _saved_game_error_none)
	{
		file_copy_close(file);
		saved_game_file_copy_finish(file, false);
	}
	return result;
}

// Writes a save's directory followed by the data file's name for its type to path.
inline void saved_game_file_build_path(char *path, const char *folder, long type)
{
	strncpy(path, folder, k_saved_game_path_capacity);
	path[k_saved_game_path_capacity - 1] = 0;
	string_append_suffix(path, saved_game_type_get_storage_name(type));
}

// Writes the path of the main save to path, which holds k_saved_game_path_capacity bytes.
// @retail 0x2ad760
void saved_game_file_get_path(const s_saved_game_file *file, char *path)
{
	if (file->temporary)
	{
		strncpy(path, "t:\\blam", k_saved_game_path_capacity);
		path[k_saved_game_path_capacity - 1] = 0;
	}
	else
	{
		saved_game_file_build_path(path, file->location.directory, file->location.type);
	}
}

// The worker's shared scratch buffer (async.h).
s_async_scratch_buffer g_async_scratch_buffer;

/* The steps of a signed read, in s_signed_file_read_parameters::state. */
enum
{
	_signed_file_read_header = 0,
	_signed_file_read_body,
	_signed_file_read_signature
};

/* A signed read's request and its state between two turns. The header is the start of the saved campaign
   (s_saved_state_header). The campaign menu keeps only this part, to learn the level and difficulty. The body is the
   rest. The stored signature follows the header and body and covers both. The record is packed because a task copies
   at most k_async_work_parameter_bytes, one byte less than it would take with alignment. */
#pragma pack(push, 1)
struct s_signed_file_read_parameters
{
	void *header;
	dword header_size;
	byte *body;
	dword body_size;
	HANDLE file;
	dword body_offset;
	HANDLE signature_handle;
	s_saved_game_file_task *task;
	bool non_roamable;
	char state;
};
#pragma pack(pop)

/* Takes the shared buffer for a task and returns it. The record keeps which task owns the buffer and whether it
   uses external storage. */
__forceinline byte *job_thread_buffer_claim(s_async_task *task)
{
	g_async_scratch_buffer.owner = task;
	g_async_scratch_buffer.external = g_async_scratch_buffer.buffer != g_async_scratch_buffer.storage;
	return g_async_scratch_buffer.buffer;
}

/* Returns the size of the shared buffer in bytes. */
__forceinline dword job_thread_buffer_size()
{
	return g_async_scratch_buffer.size;
}

/* Advances a signed read by one step: the header, then the body, then the signature. With no destination for the
   body, the task still reads it in chunks through the shared buffer to check both parts. */
// @retail 0x2ad7c0
PRIVATE long __stdcall signed_file_read_work(s_async_task *task, void *parameters_view, long parameters_size)
{
	s_signed_file_read_parameters *parameters = (s_signed_file_read_parameters *)parameters_view;
	dword bytes;
	real total_size = (real)(parameters->header_size + parameters->body_size + sizeof(XCALCSIG_SIGNATURE));

	parameters->task->error = _saved_game_error_failed;
	if (!parameters->task->is_cancellation_requested)
	{
		switch (parameters->state)
		{
		// Start the signature with the header, if any. To load the whole campaign, the caller passes a header size of
		// zero and gets everything before the stored signature as the body.
		case _signed_file_read_header:
		{
			parameters->file = CreateFileA(parameters->task->path, GENERIC_READ, 0, NULL, OPEN_ALWAYS, 0, NULL);
			if (parameters->file != INVALID_HANDLE_VALUE &&
				ReadFile(parameters->file, parameters->header, parameters->header_size, &bytes, NULL) &&
				bytes == parameters->header_size)
			{
				parameters->signature_handle = XCalculateSignatureBegin(parameters->non_roamable ?
					XCALCSIG_FLAG_NON_ROAMABLE : 0);
				if (parameters->signature_handle != INVALID_HANDLE_VALUE &&
					(!parameters->header_size || XCalculateSignatureUpdate(parameters->signature_handle,
						(const BYTE *)parameters->header, parameters->header_size) == ERROR_SUCCESS))
				{
					parameters->task->progress = (real)parameters->header_size / total_size;
					parameters->state = _signed_file_read_body;
					return _save_work_pending;
				}
			}
			break;
		}

		// Read into the caller's body buffer or use the scratch buffer one chunk at a time.
		// Each read contributes to the signature checked after the whole body is read.
		case _signed_file_read_body:
			if (parameters->body_offset < parameters->body_size)
			{
				byte *buffer;
				dword size;
				if (parameters->body)
				{
					buffer = parameters->body + parameters->body_offset;
					size = parameters->body_size - parameters->body_offset;
				}
				else
				{
					buffer = job_thread_buffer_claim(task);
					size = MIN(job_thread_buffer_size(), parameters->body_size - parameters->body_offset);
				}

				dword position = parameters->header_size + parameters->body_offset;
				if (SetFilePointer(parameters->file, position, NULL, FILE_BEGIN) == position &&
					ReadFile(parameters->file, buffer, size, &bytes, NULL) && bytes == size &&
					XCalculateSignatureUpdate(parameters->signature_handle, buffer, bytes) == ERROR_SUCCESS)
				{
					parameters->body_offset += bytes;
					if (parameters->body_offset >= parameters->body_size)
					{
						parameters->state = _signed_file_read_signature;
					}
					parameters->task->progress = (real)(parameters->header_size + parameters->body_offset) / total_size;
					return _save_work_pending;
				}
				break;
			}
			parameters->state = _signed_file_read_signature;
			return _save_work_pending;

		// A match sets succeeded. The task's error code stays at _saved_game_error_failed even on success.
		case _signed_file_read_signature:
		{
			dword position = parameters->header_size + parameters->body_size;
			XCALCSIG_SIGNATURE stored;
			XCALCSIG_SIGNATURE computed;

			if (SetFilePointer(parameters->file, parameters->header_size + parameters->body_size, NULL,
				FILE_BEGIN) == position &&
				ReadFile(parameters->file, &stored, sizeof(stored), &bytes, NULL) && bytes == sizeof(stored))
			{
				if (XCalculateSignatureEnd(parameters->signature_handle, &computed) == ERROR_SUCCESS)
				{
					parameters->task->succeeded = memcmp(&computed, &stored, sizeof(stored)) == 0;
				}
				parameters->signature_handle = INVALID_HANDLE_VALUE;
			}
			parameters->task->progress = 1.0f;
			break;
		}

		default:
			__assume(0);
		}
	}

	// Cancellation and read errors also abandon any unfinished signature.
	if (parameters->file != INVALID_HANDLE_VALUE)
	{
		CloseHandle(parameters->file);
	}
	if (parameters->signature_handle != INVALID_HANDLE_VALUE)
	{
		XCalculateSignatureEnd(parameters->signature_handle, NULL);
	}
	return _save_work_finished;
}

// Returns true if it queues a read of a signed file's header and body. The job tries to create
// a missing file, then fails. A null body buffer keeps just the header but still verifies both parts.
// Trust the bytes in the buffers only when the task succeeds.
// @retail 0x2ada70
bool signed_file_read_begin(const char *path, void *header, dword header_size, void *body, dword body_size,
	bool non_roamable, s_saved_game_file_task *task)
{
	s_signed_file_read_parameters parameters;

	task->is_cancellation_requested = false;
	task->succeeded = false;
	task->progress = 0.0f;
	task->error = _saved_game_error_failed;
	string_copy_bounded(task->path, path, sizeof(task->path));
	parameters.header = header;
	parameters.header_size = header_size;
	parameters.body = (byte *)body;
	parameters.body_size = body_size;
	parameters.file = INVALID_HANDLE_VALUE;
	parameters.body_offset = 0;
	parameters.signature_handle = INVALID_HANDLE_VALUE;
	parameters.task = task;
	parameters.non_roamable = non_roamable;
	parameters.state = _signed_file_read_header;
	return async_task_add_work(signed_file_read_work, sizeof(parameters), &parameters,
		k_saved_game_file_priority, &task->done) != NONE;
}

/* The steps of a signed write, in s_signed_file_write_parameters::state. */
enum
{
	_signed_file_write_reserve_header = 0,
	_signed_file_write_body,
	_signed_file_write_header,
	_signed_file_write_signature
};

/* A signed write's request and its state between two turns, packed like that of a read. */
#pragma pack(push, 1)
struct s_signed_file_write_parameters
{
	long state;
	void *header;
	dword header_size;
	void *body;
	dword body_size;
	HANDLE file;
	HANDLE signature_handle;
	s_saved_game_file_task *task;
	bool non_roamable;
	bool reserve_space_only;  /* ignores the supplied body */
};
#pragma pack(pop)

// Advances a signed write by one step: zeros for the header, the body, the real header, then the signature.
// Keep the header blank while writing the body so an interrupted body write leaves no usable header.
// The real header reaches disk before the new signature.
// A null header reserves space, extending short files with a zero signature.
// A failed size check still leads to an attempt to blank the header.
// @retail 0x2adb10
PRIVATE long __stdcall signed_file_write_work(s_async_task *task, void *parameters_view, long parameters_size)
{
	s_signed_file_write_parameters *parameters = (s_signed_file_write_parameters *)parameters_view;
	long work_status = _save_work_finished;

	parameters->task->error = _saved_game_error_failed;
	switch (parameters->state)
	{
	// A request for space alone can finish here if the file is already large enough.
	case _signed_file_write_reserve_header:
		parameters->file = CreateFileA(parameters->task->path, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
		if (parameters->file != INVALID_HANDLE_VALUE)
		{
			if (parameters->reserve_space_only)
			{
				dword file_size = GetFileSize(parameters->file, NULL);
				if (file_size != INVALID_FILE_SIZE)
				{
					if (file_size < parameters->body_size + parameters->header_size + sizeof(XCALCSIG_SIGNATURE))
					{
						parameters->state = _signed_file_write_body;
					}
					else
					{
						parameters->task->error = _saved_game_error_none;
						parameters->task->succeeded = true;
						break;
					}
				}
			}
			else
			{
				parameters->signature_handle = XCalculateSignatureBegin(parameters->non_roamable ?
					XCALCSIG_FLAG_NON_ROAMABLE : 0);
				if (parameters->signature_handle != INVALID_HANDLE_VALUE &&
					XCalculateSignatureUpdate(parameters->signature_handle, (const BYTE *)parameters->header,
						parameters->header_size) == ERROR_SUCCESS)
				{
					parameters->state = _signed_file_write_body;
				}
			}

			// Even if the size check or signature setup fails, try to blank the header.
			byte *buffer = job_thread_buffer_claim(task);
			dword buffer_size = job_thread_buffer_size();
			// job_thread_buffer_claim returned this same scratch buffer for the write.
			memset(g_async_scratch_buffer.buffer, 0, MIN(g_async_scratch_buffer.size, parameters->header_size));

			bool success = true;
			for (dword offset = 0; offset < parameters->header_size && success; offset += buffer_size)
			{
				dword size = MIN(parameters->header_size - offset, buffer_size);
				dword bytes;
				success = SetFilePointer(parameters->file, offset, NULL, FILE_BEGIN) == offset &&
					WriteFile(parameters->file, buffer, size, &bytes, NULL) && bytes == size;
			}
			// The PC version ends the save here if the size check or signature setup fails.
			// If blanking the header succeeds, the console retries this step. The player can wait forever
			// if the same failure and successful header write keep recurring.
			if (success PORT_AND(parameters->state != _signed_file_write_reserve_header))
			{
				work_status = _save_work_pending;
			}
		}
		break;

	case _signed_file_write_body:
		// To reserve space, write up to one buffer of zeros ending where the signature begins.
		// If the body is shorter than the buffer, the write can start in the header.
		if (parameters->reserve_space_only)
		{
			byte *buffer = job_thread_buffer_claim(task);
			dword size = job_thread_buffer_size();
			long offset = parameters->body_size - g_async_scratch_buffer.size + parameters->header_size;
			offset = offset > 0 ? offset : 0;
			memset(g_async_scratch_buffer.buffer, 0, g_async_scratch_buffer.size);
			size = MIN(parameters->body_size - offset + parameters->header_size, size);
			dword bytes;
			if (SetFilePointer(parameters->file, offset, NULL, FILE_BEGIN) == offset &&
				WriteFile(parameters->file, buffer, size, &bytes, NULL) && size == bytes)
			{
				parameters->state = _signed_file_write_header;
				work_status = _save_work_pending;
			}
		}
		else
		{
			// The signature covers the header first, even though the body reaches disk first.
			dword position = parameters->header_size;
			const BYTE *body = (const BYTE *)parameters->body;
			dword body_size = parameters->body_size;
			dword bytes;
			if (SetFilePointer(parameters->file, position, NULL, FILE_BEGIN) == position &&
				WriteFile(parameters->file, body, body_size, &bytes, NULL) && bytes == body_size &&
				XCalculateSignatureUpdate(parameters->signature_handle, body, bytes) == ERROR_SUCCESS)
			{
				parameters->state = _signed_file_write_header;
				work_status = _save_work_pending;
			}
		}
		break;

	// Replace the reserved bytes only for a save with a real header.
	case _signed_file_write_header:
	{
		dword bytes;
		if (parameters->reserve_space_only ||
			SetFilePointer(parameters->file, 0, NULL, FILE_BEGIN) == 0 &&
			WriteFile(parameters->file, parameters->header, parameters->header_size, &bytes, NULL) &&
				bytes == parameters->header_size)
		{
			parameters->state = _signed_file_write_signature;
			work_status = _save_work_pending;
		}
		break;
	}

	// Write a blank signature for an extension and the computed signature for a save.
	case _signed_file_write_signature:
	{
		XCALCSIG_SIGNATURE signature;
		dword bytes;
		bool success = true;
		if (parameters->reserve_space_only)
		{
			memset(&signature, 0, sizeof(signature));
		}
		else
		{
			success = XCalculateSignatureEnd(parameters->signature_handle, &signature) == ERROR_SUCCESS;
			parameters->signature_handle = INVALID_HANDLE_VALUE;
		}
		dword position = parameters->header_size + parameters->body_size;
		if (success &&
			SetFilePointer(parameters->file, position, NULL, FILE_BEGIN) == position &&
			WriteFile(parameters->file, &signature, sizeof(signature), &bytes, NULL) && bytes == sizeof(signature))
		{
			parameters->task->error = _saved_game_error_none;
			parameters->task->succeeded = true;
		}
		break;
	}

	default:
		__assume(0);
	}

	// A pending write keeps its open handles for the next turn.
	if (work_status)
	{
		if (parameters->file != INVALID_HANDLE_VALUE)
		{
			CloseHandle(parameters->file);
		}
		if (parameters->signature_handle != INVALID_HANDLE_VALUE)
		{
			XCalculateSignatureEnd(parameters->signature_handle, NULL);
		}
	}
	return work_status;
}

// Returns true if it queues a write of the header, body and signature. A null header reserves
// space only. The job then ignores the body and tries to blank the header unless the size
// check confirms enough space.
// @retail 0x2adec0
bool signed_file_write_begin(const char *path, void *header, dword header_size, void *body, dword body_size,
	bool non_roamable, s_saved_game_file_task *task)
{
	s_signed_file_write_parameters parameters;

	task->is_cancellation_requested = false;
	task->succeeded = false;
	task->progress = k_saved_game_progress_hidden;
	task->error = _saved_game_error_failed;
	string_copy_bounded(task->path, path, sizeof(task->path));
	parameters.state = _signed_file_write_reserve_header;
	parameters.header = header;
	parameters.header_size = header_size;
	parameters.body = body;
	parameters.body_size = body_size;
	parameters.file = INVALID_HANDLE_VALUE;
	parameters.signature_handle = INVALID_HANDLE_VALUE;
	parameters.task = task;
	parameters.non_roamable = non_roamable;
	parameters.reserve_space_only = header == NULL;
	return async_task_add_work(signed_file_write_work, sizeof(parameters), &parameters,
		k_saved_game_file_priority, &task->done) != NONE;
}

// Opens a save, reads size bytes into buffer and checks the signature that follows them in the file.
// The task reports success only if the signature matches.
// @retail 0x2adf70
void saved_game_file_read(s_file_location *file, void *buffer, dword size, bool non_roamable,
	s_saved_game_file_task *task)
{
	dword error;

	if (file_ref_open(file, _file_open_flag_read | _file_open_flag_silent, &error))
	{
		task->error = _saved_game_error_damaged;
		if (file_ref_read_buffer(file, size, true, buffer))
		{
			HANDLE signature_handle = XCalculateSignatureBegin(non_roamable ? XCALCSIG_FLAG_NON_ROAMABLE : 0);
			if (signature_handle != INVALID_HANDLE_VALUE)
			{
				XCALCSIG_SIGNATURE computed;
				XCALCSIG_SIGNATURE stored;

				XCalculateSignatureUpdate(signature_handle, (const BYTE *)buffer, size);
				if (XCalculateSignatureEnd(signature_handle, &computed) == ERROR_SUCCESS &&
					file_ref_read_at(file, size, sizeof(stored), false, &stored) &&
					memcmp(&computed, &stored, sizeof(stored)) == 0)
				{
					task->succeeded = true;
					task->error = _saved_game_error_none;
				}
			}
		}
		file_ref_close_and_reset(file);
	}
}

// Writes the save data followed by its signature. Both writes must succeed.
// @retail 0x2ae090
void saved_game_file_write(s_file_location *file, void *buffer, dword size, bool non_roamable,
	s_saved_game_file_task *task)
{
	dword error;

	if (file_ref_open(file, _file_open_flag_write, &error))
	{
		task->error = _saved_game_error_no_space;
		if (file_ref_write_buffer(file, size, buffer))
		{
			HANDLE signature_handle = XCalculateSignatureBegin(non_roamable ? XCALCSIG_FLAG_NON_ROAMABLE : 0);
			if (signature_handle != INVALID_HANDLE_VALUE)
			{
				XCALCSIG_SIGNATURE signature;

				XCalculateSignatureUpdate(signature_handle, (const BYTE *)buffer, size);
				if (XCalculateSignatureEnd(signature_handle, &signature) == ERROR_SUCCESS &&
					file_ref_write_at(file, size, sizeof(signature), &signature))
				{
					task->succeeded = true;
					task->error = _saved_game_error_none;
				}
			}
		}
		file_ref_close_and_reset(file);
	}
}
