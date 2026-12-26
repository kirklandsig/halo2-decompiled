/* The asynchronous queue runs higher priorities first. Use async_category_has_tasks to check for work
   in a category. The worker sets done only when the callback returns 1, even if a file operation failed. */
#ifndef ASYNC_H
#define ASYNC_H

#include "base_definitions.h"
#include <xtl.h>
#include "job_queue.h"

/* What a task is for. Waiting for a category waits for all of its tasks (async_category_has_tasks). */
enum e_async_task_purpose
{
	_async_category_map_slots,             /* the files on the hard disk that maps are copied to */
	_async_category_map_copy,
	_async_category_map_tags,              /* also the file of recently met players */
	_async_category_textures,
	_async_category_geometry,
	_async_category_sounds,
	_async_category_animations,
	_async_category_fonts,
	_async_category_saved_state            /* saved games and preferences */
};

/* The usual priority of a task whose result the game waits for. The caches use 7 and 8 for what is needed at
   once, and lower ones for what is only likely to be needed. */
enum { k_async_priority_waited_for = 6 };

enum { k_async_node_count = 150 };

/* Each list has its own mutex. The worker takes one semaphore count per callback and restores it
   if the task needs another turn. */
struct s_async_globals
{
	HANDLE thread;
	HANDLE free_list_mutex;
	HANDLE work_list_mutex;
	HANDLE work_semaphore;
	long task_id_counter;
	s_job_node nodes[k_async_node_count];
	s_job_node *free_list;
	s_job_node *work_list;
	long tasks_added;
};

/* The worker uses storage unless a separate buffer is supplied. When a task claims the buffer,
   owner records the task and external says whether the buffer differs from storage. */
struct s_async_scratch_buffer
{
	byte storage[0x8000];
	s_async_task *owner;
	byte *buffer;
	dword size;
	bool external;
};

extern s_async_globals async_globals;
extern s_async_scratch_buffer g_async_scratch_buffer;

/* Read ordering uses the file and offset of the last read compared during insertion. */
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
void async_wait_until_done(bool volatile *done, bool keeps_sound_running);
unsigned long __stdcall async_thread_proc(void *unused);

/* The nonblocking file operations return a task number. */
/* The values for opening a file are in async_file_tasks.h. */
long async_open_queue_task(char const *path, dword access_flags, long disposition, dword file_flags, long category, long priority, s_file_handle *file, bool volatile *done);
bool async_copy_file(s_file_handle source, s_file_handle destination, long category);
long async_read_queue_task(s_file_handle file, void *buffer, dword size, dword offset, long category, long priority, dword *bytes_read, bool volatile *done);

/* Bit 0 requests a flush when the write task ends. The structure matches the original's code. */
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

/* Takes a task node from the free list, waiting until there is one. */
s_job_node *__fastcall async_task_node_allocate(void);

/* Sets up the task lists, mutexes and semaphore and starts the worker thread. */
void __fastcall async_queue_start(void);

/* The count includes a running task because it stays on the list until its callback finishes. */
long __fastcall async_count_pending_tasks(void);

/* Changes the priority of a queued task and moves it to its new place. False if the task is gone. */
bool __fastcall async_task_set_priority(long task_id, long priority);

#endif
