/* File references, which name a file or a directory by its path, and the operations on them (files.cpp). */

#ifndef FILES_H
#define FILES_H

#include "base_definitions.h"
#include <xtl.h>
#include "layout_checks.h"

/* the characters "filo" */
#define FILE_REFERENCE_SIGNATURE 0x66696c6f

enum { k_file_path_capacity = 256 }; /* Includes the terminating zero. */

enum e_file_reference_flags
{
	_file_reference_flag_is_file = 1 << 0 /* clear for a directory */
};

/* Of bits 5 through 8, file_ref_open uses only the highest set bit. */
enum e_file_open_flags
{
	_file_open_flag_read = 1 << 0,
	_file_open_flag_write = 1 << 1,
	_file_open_flag_append = 1 << 2, /* starts at the end of the file */
	_file_open_flag_share_read = 1 << 3, /* lets others read while it is open for writing */
	_file_open_flag_silent = 1 << 4, /* Skips clearing the system error on failure. */
	_file_open_flag_temporary = 1 << 5,
	_file_open_flag_delete_on_close = 1 << 6,
	_file_open_flag_random_access = 1 << 7,
	_file_open_flag_sequential_scan = 1 << 8
};

/* These codes describe failures to open the file. A failed append seek leaves the code at zero. */
enum e_file_open_error
{
	_file_open_error_none = 0,
	_file_open_error_file_not_found,
	_file_open_error_access_denied,
	_file_open_error_path_not_found,
	_file_open_error_invalid_drive,
	_file_open_error_sharing_violation,
	_file_open_error_unknown
};

/* A file reference: a path that names a file or a directory. handle and position are those of the file while
   it is open. saved_game_directory_scan.cpp has its own version of this record, s_storage_file_reference,
   with both in one 64-bit field to match the original's code. */
struct s_file_location
{
	dword signature; /* FILE_REFERENCE_SIGNATURE */
	union
	{
		word flags; /* e_file_reference_flags */
		byte low_flags; /* The low byte of flags, for code that reaches the file bit as a byte, such as file_reference_get_path. */
	};
	short location; /* NONE on creation. Search results copy the directory's value. Nothing acts on it. */
	char path[k_file_path_capacity];
	HANDLE handle;
	dword position; /* Cached byte offset. A failed seek stores INVALID_SET_FILE_POINTER, except during open. */
};
CHECK_SIZE(s_file_location, 0x110);
CHECK_OFFSET(s_file_location, handle, 0x108);

/* Initializes and returns the supplied reference without touching the disk. Truncates a name
   that would fill the path, leaving room for the terminating zero. */
s_file_location *file_ref_create(s_file_location *file, bool directory, const char *name);

/* Creates a directory or creates an empty file, replacing any existing file. Leaves it closed. */
bool file_ref_create_on_disk(s_file_location *file);

/* Deletes a file only if resetting its attributes succeeds. For a directory calls RemoveDirectoryA directly. */
bool file_ref_delete(s_file_location *file);

/* Returns true if the path has readable attributes, regardless of the file bit.
   Leaves the system error set for a missing file or path and clears it for other failures. */
bool file_ref_exists(s_file_location *file);

/* Opens an existing file with e_file_open_flags. Always writes an e_file_open_error to error.
   Append seeks to the end once. A failed seek closes the handle and returns false. */
bool file_ref_open(s_file_location *file, dword flags, dword *error);

/* Closes an open file. Clears the handle and position only on success. */
bool file_ref_close(s_file_location *file);

/* Seeks from the start in bytes, skipping the system call at the cached position. A failed seek clears the
   system error unless silent is set. */
bool file_ref_seek(s_file_location *file, dword position, bool silent);

/* Sets the end of the file at the given byte offset after seeking there. */
bool file_ref_truncate(s_file_location *file, dword position);

/* Reads and writes return true only for a full transfer. Both advance by the actual byte count. A failed
   transfer clears the system error, so only a silent read lets the caller see the ERROR_HANDLE_EOF of a
   short read. */
bool file_ref_read(s_file_location *file, dword size, void *buffer, bool silent);
bool file_ref_write(s_file_location *file, dword size, const void *buffer);

/* Read or write at a byte offset and return true if the seek and the full transfer succeed.
   Both leave the file positioned after the bytes transferred. If the seek fails, nothing is transferred
   and the cached position holds INVALID_SET_FILE_POINTER. */
bool file_ref_read_at(s_file_location *file, dword position, dword size, bool silent, void *buffer);
bool file_ref_write_at(s_file_location *file, dword position, dword size, const void *buffer);

/* Looks up the last write time by path. On failure clears time and returns false. */
bool file_ref_modified_time(s_file_location *file, FILETIME *time);

/* Writes the current system time in the same units as file_ref_modified_time. */
void file_ref_clock_time(FILETIME *time);

/* Looks up the size by path. Writes the low 32 bits of the byte count only on success. */
bool file_ref_size(s_file_location *file, dword *size);

#endif
