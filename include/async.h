/* The asynchronous task queue (src/async.cpp) and the file operations that run on it
   (src/async_file_tasks.cpp). Common parameters: a task with a higher priority runs first, category is a
   number that async_category_has_tasks looks for, and done turns true when the task has finished. */
#ifndef ASYNC_H
#define ASYNC_H

#include "base_definitions.h"
#include <xtl.h>
#include "job_queue.h"

/* the queue: the task nodes, their free and work lists, the mutexes that guard the lists, and the worker
   thread, which waits on the semaphore; its count is the number of tasks to run */
struct s_async_globals
{
	HANDLE thread;
	HANDLE free_list_mutex;
	HANDLE work_list_mutex;
	HANDLE work_semaphore;
	long task_id_counter;
	s_job_node nodes[150];
	s_job_node *free_list;
	s_job_node *work_list;
	long tasks_added;
};

/* The scratch buffer of the worker thread. owner is the task that last claimed it, buffer the one in use: the
   storage, or a supplied one, which external tells. */
struct s_thread_stack
{
	byte storage[0x8000];
	s_async_task *owner;
	byte *buffer;
	dword size;
	bool external;
};

extern s_async_globals async_globals;
extern s_thread_stack g_async_scratch_buffer;

/* the file and offset of the last read passed in the work list, so that reads are ordered by position */
struct s_async_insert_state
{
	dword file;
	dword offset;
	bool valid;
};

bool async_task_should_run_before(
	s_async_insert_state *state,
	async_work_callback callback,
	s_async_task const *task,
	long priority,
	async_work_callback other_callback,
	s_async_task const *other_task,
	long other_priority);

void async_work_list_insert(s_job_node *node);
long async_task_queue(s_job_node *node);
bool async_category_has_tasks(long category);
long async_task_submit(long priority, s_async_task *task, long category, async_work_callback callback, bool volatile *done);
void async_wait_until_done(bool volatile *done, bool idle);
unsigned long __stdcall async_thread_proc(void *parameter);

/* the file operations; those that queue a task return its number */
long async_open_queue_task(char const *path, dword access_flags, long disposition, dword file_flags, long category, long priority, s_file_handle *file, bool volatile *done);
bool async_copy_file(s_file_handle source, s_file_handle destination, long category);
long async_read_queue_task(s_file_handle file, void *buffer, dword size, dword offset, long category, long priority, dword *bytes_read, bool volatile *done);
/* The options of a write. Bit 0: flush the file once the data is written. It is a structure to match the
   original's code. */
struct s_file_write_flags
{
	dword bits;

	s_file_write_flags(dword value) { bits = value; }
};

long async_write_queue_task(s_file_handle file, void const *buffer, dword size, dword offset, s_file_write_flags flags, long category, long priority, dword *bytes_written, bool volatile *done);

long async_copy_position(s_file_handle source, s_file_handle destination, void *buffer, dword size, dword source_offset, dword destination_offset, long category, long priority, dword *bytes_copied, bool volatile *done);
long async_resize_queue_task(s_file_handle file, dword size, long category, long priority, bool *success, bool volatile *done);
long async_load_whole_queue_task(char const *path, void *buffer, dword buffer_size, long category, long priority, dword volatile *size, bool *success, bool volatile *done);
long async_close_queue_task(s_file_handle file, long category, long priority, bool volatile *done);
long async_size_queue_task(s_file_handle file, long category, long priority, dword *size, bool volatile *done);
long async_flush_file(s_file_handle file, long category, long priority, bool volatile *done);
void async_flush_file_blocking(s_file_handle file, long category);

#endif
