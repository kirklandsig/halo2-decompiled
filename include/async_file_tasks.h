/* File creation through the asynchronous task queue. */

#ifndef ASYNC_FILE_TASKS_H
#define ASYNC_FILE_TASKS_H

#include "base_definitions.h"

struct s_file_location;
struct s_file_handle;

/* What async_open_queue_task and async_create_file_blocking open a file for, whether it has to be there, and how it
   will be read. */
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
	_async_file_open_or_create_with_directories,
	_async_file_empty_existing
};

enum e_async_file_flags
{
	_async_file_flag_no_buffering = 1 << 0,
	_async_file_flag_random_access = 1 << 1,
	_async_file_flag_sequential_access = 1 << 2
};

/* Opens or creates the file of a file reference at priority 6 and waits until it is done. */
void __fastcall async_create_file_blocking(
	s_file_location const *reference, dword access_flags, long disposition, dword file_flags,
	long category, s_file_handle *file);

#endif
