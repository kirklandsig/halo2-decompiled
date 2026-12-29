/* The worker thread runs file operations, font loads and other queued tasks in steps.
   The free list and the priority queue share 150 nodes of 0x40 bytes each.
   A separate mutex guards each list. */

#ifndef JOB_QUEUE_H
#define JOB_QUEUE_H

#include "base_definitions.h"

enum
{
	k_async_task_word_count = 10,
	k_async_work_parameter_bytes = 0x23,
	k_font_file_name_capacity = 32
};

/* Tasks copy an open file's handle by value. An open request takes a pointer to receive the handle. */
struct s_file_handle
{
	void *handle;
};

/* The worker opens path and stores the handle in file, or INVALID_HANDLE_VALUE on failure. */
struct s_create_file_task
{
	char const *path;
	dword access;
	dword share_mode;
	dword creation_disposition;
	dword flags;
	s_file_handle *file;
	bool create_path; /* Create missing directories and retry a failed open. */
};

/* The worker seeks both files to the start and copies in 64 KB steps. It writes the last short read
   and leaves any old data beyond the copied bytes in the destination. */
struct s_copy_file_task
{
	long state; /* Next seek, read, write or completion step. */
	s_file_handle source;
	s_file_handle destination;
	dword size; /* Source size in bytes. */
	dword bytes_read; /* Most recent read. */
	dword bytes_written; /* Running total. */
	void *buffer;
	bool *success;
};

/* The worker reads up to size bytes, stopping early on a short read. */
struct s_read_position_task
{
	s_file_handle file;
	void *buffer;
	dword size;
	dword offset; /* Next file position in bytes from the start. */
	dword *bytes_read_out; /* Optional running total. */
	dword bytes_read;
};

/* The worker writes up to size bytes, stopping early on a short write. */
struct s_write_position_task
{
	s_file_handle file;
	void const *buffer;
	dword size;
	dword offset; /* Next file position in bytes from the start. */
	dword *bytes_written_out; /* Optional total at the last write. */
	dword bytes_written;
	dword flags; /* k_async_write_flush_flag requests a flush on completion. */
};

/* Copies size bytes from a place in one file to a place in another. The worker alternates reads and writes with
   a buffer that must hold the whole range.
   A short read ends the copy without writing those bytes. A short write counts the bytes written and stops. */
struct s_copy_range_task
{
	s_file_handle source;
	s_file_handle destination;
	dword source_offset;
	dword destination_offset;
	void *buffer;
	dword size;
	dword *bytes_copied_out;
	dword bytes_copied;
	long writing; /* Zero to read next, nonzero to write. */
};

/* The worker moves the end of the file to size bytes and reports success if requested. */
struct s_set_file_size_task
{
	s_file_handle file;
	dword size;
	bool *success;
};

/* The worker opens the file, measures it, then reads as much as fits in buffer and closes the file. */
struct s_read_entire_file_task
{
	char const *path;
	void *buffer;
	dword buffer_size;
	dword volatile *size_out; /* Optional full size in bytes, even when the read is shorter. */
	bool *success;
	s_file_handle file;
	dword size; /* NONE until the file has been measured. */
};

/* A queued close, flush or size lookup. Only a size lookup writes size_out. */
struct s_file_task
{
	s_file_handle file;
	dword *size_out;
};

/* The font loader opens the file called name in the font cache directory and reads its header into entry
   font_index of the loaded fonts. */
struct s_font_load_task
{
	long font_index;
	dword unused04; /* Stays zero. The worker reads only the other two fields. */
	char name[k_font_file_name_capacity];
};

union s_async_task;

/* A function queued by async_task_add_work. Each turn it receives the task, its copy of the parameters and
   their size in bytes. Return _async_callback_continue for another turn or _async_callback_complete to set done. */
typedef long (__stdcall *async_task_work_function)(s_async_task *task, void *parameters, long parameters_size);

/* The queue keeps a private copy of the callback parameters for successive turns on the worker. */
struct s_work_task
{
	async_task_work_function callback;
	byte parameters[k_async_work_parameter_bytes];
	char parameters_size;
};

/* The callback selects the task layout. The queue copies the record, so the caller must keep
   any buffers it points to alive until the task finishes. */
union s_async_task
{
	dword data[k_async_task_word_count];
	s_create_file_task create_file;
	s_copy_file_task copy_file;
	s_read_position_task read_position;
	s_write_position_task write_position;
	s_copy_range_task copy_range;
	s_set_file_size_task set_file_size;
	s_read_entire_file_task read_entire_file;
	s_file_task file;
	s_font_load_task font_header_load;
	s_work_task work;
};

/* What a callback returns. A task that continues stays in the queue for another turn. Any other result ends
   the task, but only _async_callback_complete sets done. */
enum
{
	_async_callback_continue = 0,
	_async_callback_complete = 1
};

/* The worker calls this function once per turn. For tasks from async_task_add_work, async_task_execute_work
   calls the caller's async_task_work_function and returns its result. */
typedef long (__stdcall *async_work_callback)(s_async_task *task);

/* Each node belongs to the free list or the work queue. Unlinking sets task_id to NONE.
   While queued, task_id holds the task number. The low eight bits select the node and the high bits count
   submissions, so reusing a node gives it a new task number. */
struct s_job_node
{
	long priority; /* Higher priorities run first. */
	long task_id;
	s_async_task task;
	long category; /* e_async_task_purpose, used to wait for a group of tasks. */
	async_work_callback callback;
	bool volatile *done;
	s_job_node *next;
};

/* Queues callback for the worker with a copy of its parameters, clears done and returns the task number.
   Only a callback result of 1 sets done. The copy holds at most k_async_work_parameter_bytes. An oversized
   request leaves done untouched, queues no work and returns an undefined value. */
long async_task_add_work(
	async_task_work_function callback, long parameters_size, void *parameters, long priority, bool volatile *done);

#endif
