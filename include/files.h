/* File references, which name a file or a directory by its path, and the operations on them (files.cpp). */

#ifndef FILES_H
#define FILES_H

#include "base_definitions.h"
#include <xtl.h>
#include "layout_checks.h"

/* the characters "filo" */
#define FILE_REFERENCE_SIGNATURE 0x66696c6f

enum { k_file_path_capacity = 256 }; // Includes the terminating zero.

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
   it is open. */
struct s_file_location
{
	dword signature; /* FILE_REFERENCE_SIGNATURE */
	union
	{
		word flags; /* e_file_reference_flags */
		byte low_flags; /* The path reader tests the file bit with a byte load. */
	};
	short location;
	char path[k_file_path_capacity];
	HANDLE handle;
	dword position;
};
CHECK_SIZE(s_file_location, 0x110);
CHECK_OFFSET(s_file_location, handle, 0x108);

s_file_location *file_ref_create(s_file_location *file, bool directory, const char *name);
bool file_ref_create_on_disk(s_file_location *file);
bool file_ref_delete(s_file_location *file);
bool file_ref_exists(s_file_location *file);
bool file_ref_open(s_file_location *file, dword flags, dword *error);
bool file_ref_close(s_file_location *file);
bool file_ref_seek(s_file_location *file, dword position, bool silent);
bool file_ref_truncate(s_file_location *file, dword position);
bool file_ref_read(s_file_location *file, dword size, void *buffer, bool silent);
bool file_ref_write(s_file_location *file, dword size, const void *buffer);
bool file_ref_read_at(s_file_location *file, dword position, dword size, bool silent, void *buffer);
bool file_ref_write_at(s_file_location *file, dword position, dword size, const void *buffer);
bool file_ref_modified_time(s_file_location *file, FILETIME *time);
void file_ref_clock_time(FILETIME *time);
bool file_ref_size(s_file_location *file, dword *size);

#endif
