/* File creation through the asynchronous task queue. */

#ifndef ASYNC_FILE_TASKS_H
#define ASYNC_FILE_TASKS_H

#include "base_definitions.h"

struct file_reference_data;
struct s_file_handle;

/* Opens or creates the file of a file reference at priority 6 and waits until it is done. */
void __fastcall async_create_file_blocking(
	file_reference_data const *s_file_path_record, dword access_flags, long disposition, dword file_flags,
	long category, s_file_handle *file);

#endif
