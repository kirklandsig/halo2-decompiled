/* Open options for queued file requests and a blocking open by file reference. */

#ifndef ASYNC_FILE_TASKS_H
#define ASYNC_FILE_TASKS_H

#include "base_definitions.h"

/* The access bits can be combined. Readers can share a file. A writer opens it exclusively. */
enum e_async_file_access
{
	_async_file_access_read = 1 << 0,
	_async_file_access_write = 1 << 1
};

enum e_async_file_disposition
{
	_async_file_open_existing = 0,
	_async_file_replace_or_create,
	_async_file_only_if_absent,
	_async_file_open_or_create,
	_async_file_open_or_create_with_directories,  /* on failure, try to create the directories and open again */
	_async_file_empty_existing
};

/* Random access takes precedence if both access patterns are requested. */
enum e_async_file_flags
{
	_async_file_flag_no_buffering = 1 << 0,
	_async_file_flag_random_access = 1 << 1,
	_async_file_flag_sequential_access = 1 << 2
};

struct s_file_location;
struct s_file_handle;

/* Waits for the worker to open or create the file named by reference, as disposition requests.
   On failure, file->handle is INVALID_HANDLE_VALUE. */
void __fastcall async_create_file_blocking(
	s_file_location const *reference, dword access_flags, long disposition, dword file_flags,
	long category, s_file_handle *file);

#endif
