/* File creation through the asynchronous task queue. */

#ifndef ASYNC_FILE_TASKS_H
#define ASYNC_FILE_TASKS_H

#include "base_definitions.h"

struct s_file_reference;
struct s_file_handle;

/* Opens or creates the file of a file reference at priority 6 and waits until it is done. */
void __fastcall async_create_file_blocking(
	s_file_reference const *reference, dword access_flags, long disposition, dword file_flags,
	long category, s_file_handle *file);

#endif
