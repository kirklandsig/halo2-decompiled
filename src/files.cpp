// @flags /O2 /Gr
/* Creates file and directory references and uses them to work with files on disk.
   Start with file_ref_create to name a path and file_ref_open to open an existing file.
   Seeks, reads and writes maintain the position in the reference.
   Most failures clear the system error after reading it. Silent opens, seeks and reads skip clearing it. */

#include "files.h"
#include "file_search.h"

#define k_invalid_file_attributes 0xFFFFFFFF

/* Makes a reference to a file, or to a directory, by its path. The flags are clear when they are tested, so
   the last part is never removed. Long names are truncated. Written this way to match the original's code. */
// @retail 0x136710
s_file_location *file_ref_create(s_file_location *file, bool directory, const char *name)
{
	memset(file, 0, sizeof(s_file_location));
	file->signature = FILE_REFERENCE_SIGNATURE;
	file->location = NONE;
	if (directory)
	{
		file_path_append_name(file->path, name);
		return file;
	}

	if (file->flags & _file_reference_flag_is_file)
	{
		file_path_string_cut_last_part(file->path);
	}
	file_path_append_name(file->path, name);
	file->flags |= _file_reference_flag_is_file;
	return file;
}

/* Creates the file or directory that the reference names and returns true on success.
   Creating a file empties any existing file at that path. */
// @retail 0x1367d0
bool file_ref_create_on_disk(s_file_location *file)
{
	char path[k_file_path_capacity] = { 0 };
	file_path_make_absolute(file->path, path);

	if (file->flags & _file_reference_flag_is_file)
	{
		HANDLE handle = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (handle != INVALID_HANDLE_VALUE)
		{
			CloseHandle(handle);
			return true;
		}
	}
	else if (CreateDirectoryA(path, NULL))
	{
		return true;
	}

	GetLastError();
	SetLastError(ERROR_SUCCESS);
	return false;
}

/* Deletes the named file or directory and returns true on success.
   For a file, it first resets the attributes so it can delete even a read-only file.
   If the reset fails, it skips deletion. If deletion then fails, the attributes stay reset. */
// @retail 0x136860
bool file_ref_delete(s_file_location *file)
{
	char path[k_file_path_capacity] = { 0 };
	file_path_make_absolute(file->path, path);

	if (file->flags & _file_reference_flag_is_file)
	{
		if (SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL) && DeleteFileA(path))
		{
			return true;
		}
	}
	else if (RemoveDirectoryA(path))
	{
		return true;
	}

	GetLastError();
	SetLastError(ERROR_SUCCESS);
	return false;
}

/* Tells whether the file or directory exists, which it does if the system can read its attributes. A missing file or
   path leaves the system error set, while any other failure clears it. */
// @retail 0x1368f0
bool file_ref_exists(s_file_location *file)
{
	char path[k_file_path_capacity] = { 0 };
	bool success = false;
	file_path_make_absolute(file->path, path);

	if (GetFileAttributesA(path) != k_invalid_file_attributes)
	{
		success = true;
	}
	else if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND)
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return success;
}

/* Opens an existing file using e_file_open_flags and returns true if the open and any
   requested append seek succeed. It reports an open failure through error.
   If the append seek fails, the file closes and the call returns false with error still zero. */
// @retail 0x136970
bool file_ref_open(s_file_location *file, dword flags, dword *error)
{
	bool success = false;
	char path[k_file_path_capacity] = { 0 };
	dword access = 0;
	dword share = 0;
	dword attributes = FILE_ATTRIBUTE_NORMAL;

	*error = _file_open_error_none;
	file_path_make_absolute(file->path, path);

	// Readers share the file by default. Writers have to allow sharing explicitly.
	if (flags & _file_open_flag_read)
	{
		access = GENERIC_READ;
	}
	if (flags & _file_open_flag_write)
	{
		access |= GENERIC_WRITE;
	}
	if (!(flags & _file_open_flag_write) || (flags & _file_open_flag_share_read))
	{
		share = FILE_SHARE_READ;
	}

	// Only the last requested attribute in this list reaches CreateFileA.
	if (flags & _file_open_flag_temporary)
	{
		attributes = FILE_ATTRIBUTE_TEMPORARY;
	}
	if (flags & _file_open_flag_delete_on_close)
	{
		attributes = FILE_FLAG_DELETE_ON_CLOSE;
	}
	if (flags & _file_open_flag_random_access)
	{
		attributes = FILE_FLAG_RANDOM_ACCESS;
	}
	if (flags & _file_open_flag_sequential_scan)
	{
		attributes = FILE_FLAG_SEQUENTIAL_SCAN;
	}

	HANDLE handle = CreateFileA(path, access, share, NULL, OPEN_EXISTING, attributes, NULL);
	if (handle == INVALID_HANDLE_VALUE)
	{
		switch (GetLastError())
		{
		case ERROR_FILE_NOT_FOUND:
			*error = _file_open_error_file_not_found;
			break;
		case ERROR_PATH_NOT_FOUND:
			*error = _file_open_error_path_not_found;
			break;
		case ERROR_INVALID_DRIVE:
			*error = _file_open_error_invalid_drive;
			break;
		case ERROR_ACCESS_DENIED:
			*error = _file_open_error_access_denied;
			break;
		case ERROR_SHARING_VIOLATION:
			*error = _file_open_error_sharing_violation;
			break;
		case ERROR_INVALID_NAME:
			*error = _file_open_error_unknown;
			break;
		default:
			*error = _file_open_error_unknown;
			break;
		}
	}
	else
	{
		// An append open succeeds only if the initial seek reaches the end.
		file->handle = handle;
		file->position = 0;
		success = true;
		if (flags & _file_open_flag_append)
		{
			file->position = SetFilePointer(handle, 0, NULL, FILE_END);
			if (file->position == INVALID_SET_FILE_POINTER)
			{
				CloseHandle(file->handle);
				file->handle = NULL;
				file->position = 0;
				success = false;
			}
		}
	}

	if (!success && !(flags & _file_open_flag_silent))
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return success;
}

/* Closes an open file and returns true if the handle closes successfully.
   Clears the handle and position only on success. */
// @retail 0x136bb0
bool file_ref_close(s_file_location *file)
{
	bool success = false;
	if (CloseHandle(file->handle))
	{
		file->handle = NULL;
		file->position = 0;
		success = true;
	}
	else
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return success;
}

/* Returns true if the cached position already matches the requested byte offset from the start
   or if the seek succeeds. A failed seek stores the failure value as the position. */
// @retail 0x136bf0
bool file_ref_seek(s_file_location *file, dword position, bool silent)
{
	if (file->position == position)
	{
		return true;
	}
	dword seek_position = SetFilePointer(file->handle, position, NULL, FILE_BEGIN);
	bool success = seek_position != INVALID_SET_FILE_POINTER;
	file->position = seek_position;
	if (!success && !silent)
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return success;
}

// Sets the file length to the requested byte offset and returns true if any necessary seek
// and the call to SetEndOfFile succeed.
// @retail 0x136c40
bool file_ref_truncate(s_file_location *file, dword position)
{
	bool result;
	bool seek_succeeded = true;
	if (file->position != position)
	{
		dword seek_position = SetFilePointer(file->handle, position, NULL, FILE_BEGIN);
		file->position = seek_position;
		seek_succeeded = seek_position != INVALID_SET_FILE_POINTER;
		if (!seek_succeeded)
		{
			GetLastError();
			SetLastError(ERROR_SUCCESS);
		}
	}
	if (seek_succeeded && SetEndOfFile(file->handle))
	{
		result = true;
	}
	else
	{
		result = false;
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return result;
}

// Reads from the current file position and returns true only if it reads all the requested bytes.
// A short read returns false but leaves the bytes in the buffer and advances past them.
// @retail 0x136ca0
bool file_ref_read(s_file_location *file, dword size, void *buffer, bool silent)
{
	dword bytes_read;
	bool success = false;
	if (ReadFile(file->handle, buffer, size, &bytes_read, NULL))
	{
		if (bytes_read == size)
		{
			success = true;
		}
		else
		{
			SetLastError(ERROR_HANDLE_EOF);
		}
	}
	file->position += bytes_read;
	if (!success && !silent)
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return success;
}

/* Writes at the current file position and returns true only if it writes all the requested bytes.
   A short write advances the position by the bytes written and returns false. */
// @retail 0x136d00
bool file_ref_write(s_file_location *file, dword size, const void *buffer)
{
	dword bytes_written;
	bool success = false;
	BOOL result = WriteFile(file->handle, buffer, size, &bytes_written, NULL);
	if (result && bytes_written == size)
	{
		success = true;
	}
	file->position += bytes_written;
	if (!success)
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return success;
}

/* Reads from a byte offset and returns true if the seek and the full read succeed.
   A failed seek skips the read. Written this way to match the original's code: the two
   calls are not inlined. */
#pragma inline_depth(0)
// @retail 0x136d50
bool file_ref_read_at(s_file_location *file, dword position, dword size, bool silent, void *buffer)
{
	return file_ref_seek(file, position, silent) && file_ref_read(file, size, buffer, silent);
}
#pragma inline_depth(255)

/* Writes at a byte offset and returns true if it reaches that offset and writes all the requested bytes.
   Seeks only if the cached position differs. A failed seek skips the write and leaves
   the failure value in the cached position. */
// @retail 0x136d90
bool file_ref_write_at(s_file_location *file, dword position, dword size, const void *buffer)
{
	bool success = true;
	if (file->position != position)
	{
		file->position = SetFilePointer(file->handle, position, NULL, FILE_BEGIN);
		success = file->position != INVALID_SET_FILE_POINTER;
		if (!success)
		{
			GetLastError();
			SetLastError(ERROR_SUCCESS);
		}
	}
	return success && file_ref_write(file, size, buffer);
}

/* Returns true if it reads the attributes of the file or directory and stores the last write time.
   On failure, clears both halves of time and returns false. */
// @retail 0x136df0
bool file_ref_modified_time(s_file_location *file, FILETIME *time)
{
	char path[k_file_path_capacity] = { 0 };
	WIN32_FILE_ATTRIBUTE_DATA attributes;

	memset(time, 0, sizeof(FILETIME));
	file_path_make_absolute(file->path, path);
	if (GetFileAttributesExA(path, GetFileExInfoStandard, &attributes))
	{
		time->dwLowDateTime = attributes.ftLastWriteTime.dwLowDateTime;
		time->dwHighDateTime = attributes.ftLastWriteTime.dwHighDateTime;
		return true;
	}

	GetLastError();
	SetLastError(ERROR_SUCCESS);
	return false;
}

/* Gives the current system time as a file time. */
// @retail 0x136e70
void file_ref_clock_time(FILETIME *time)
{
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	*time = now;
}

// Returns true if it reads the file attributes and stores the low 32 bits of the size in bytes.
// On failure, leaves size unchanged.
// @retail 0x136e90
bool file_ref_size(s_file_location *file, dword *size)
{
	bool result = false;
	char path[k_file_path_capacity] = { 0 };
	WIN32_FILE_ATTRIBUTE_DATA attributes;

	file_path_make_absolute(file->path, path);
	if (GetFileAttributesExA(path, GetFileExInfoStandard, &attributes))
	{
		*size = attributes.nFileSizeLow;
		result = true;
	}
	else
	{
		GetLastError();
		SetLastError(ERROR_SUCCESS);
	}
	return result;
}
