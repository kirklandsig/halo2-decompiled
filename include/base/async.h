/* Queues background work and file operations for a worker that runs higher priorities first.
   Start with async_task_submit, or with async_read_queue_task for a file operation.
   The caller passes a done flag with a task and can wait for it with async_wait_until_done.
   The worker sets done only when the callback returns 1, even if a file operation failed.
   Use async_category_has_tasks to check for work in a category. */

#ifndef ASYNC_H
#define ASYNC_H

#include "base_definitions.h"
#include <xtl.h>
#include "job_queue.h"

/* Each task belongs to one category. The loader waits for whole categories to finish. */
enum e_async_task_purpose
{
	_async_category_map_slots,             /* disk slots for maps, also all work queued by async_task_add_work */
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

enum { k_async_node_count = 150, k_async_scratch_bytes = 0x8000 };

/* Each list has its own mutex. The worker takes one semaphore count per callback and restores it
   if the task needs another turn. */
struct s_async_globals
{
	HANDLE thread;
	HANDLE free_list_mutex;
	HANDLE work_list_mutex;
	HANDLE work_semaphore;
	long task_id_counter; /* Supplies the high bits of the next task number. */
	s_job_node nodes[k_async_node_count];
	s_job_node *free_list;
	s_job_node *work_list;
	long tasks_added; /* Pending tasks at the last recount plus all submissions since, even finished ones. */
};

/* Read ordering uses the file and offset of the last read compared during insertion. */
struct s_async_insert_state
{
	dword file; /* Handle of the last read, valid after the first comparison with a read. */
	dword offset; /* Bytes from the start of that file. */
	bool valid;
};

/* Flush when the write task ends. */
#define k_async_write_flush_flag 1

/* The options of a queued write (k_async_write_flush_flag). They are passed as a structure and not as a
   plain number to match the original's code. */
struct s_file_write_flags
{
	dword bits;

	s_file_write_flags(dword value) { bits = value; }
};

/* Working space that the tasks on the worker share, for example to check a signed file in chunks.
   The worker uses storage unless a separate buffer is supplied. When a task claims the buffer,
   owner records the task and external says whether the buffer differs from storage. */
struct s_async_scratch_buffer
{
	byte storage[k_async_scratch_bytes];
	s_async_task *owner;
	byte *buffer;
	dword size; /* Bytes available in buffer. */
	bool external;
};

extern s_async_globals async_globals;
extern s_async_scratch_buffer g_async_scratch_buffer;

/* Takes a task node from the free list, waiting until there is one. */
s_job_node *__fastcall async_task_node_allocate(void);

/* Sets up the task lists, mutexes, semaphore and shared scratch buffer, then starts the worker thread. */
void __fastcall async_queue_start(void);

/* Return the number of tasks on the work list. A running task counts because it stays on the list
   until its callback finishes. */
long __fastcall async_count_pending_tasks(void);

/* Returns true if it finds the queued task, sets its priority and reinserts it in the work list.
   Returns false if the task is gone. */
bool __fastcall async_task_set_priority(long task_id, long priority);

/* Returns true if task goes before other_task. Higher priority wins. At equal priority, reads queued
   by async_read_queue_task come first. Whole-file loads get no such preference.
   Between two such reads, other_task stays first unless the caller has already compared a read.
   Then the smaller unsigned difference from that last read wins, by file handle first, then by offset.
   Subtraction wraps around for values below the last one. All remaining ties favor other_task.
   The caller clears state before the first comparison. Each comparison with a read as other_task saves
   that read in state, whatever its priority. The insertion loop skips the head of the list. */
bool async_task_should_run_before(
	s_async_insert_state *state,
	async_work_callback callback,
	s_async_task const *task,
	long priority,
	async_work_callback other_callback,
	s_async_task const *other_task,
	long other_priority);

/* Inserts a task into the work list in the order of async_task_should_run_before. Only a higher priority
   can displace the head. The caller holds the work list mutex. */
void async_work_list_insert(s_job_node *node);

/* Adds the supplied node to the work list, assigns a task number, wakes the worker and returns the number. */
long async_task_queue(s_job_node *node);

/* Returns true while the work list holds a task of this category, including one whose callback still runs. */
bool async_category_has_tasks(long category);

/* Clears done, queues a copy of task and returns its number. The caller keeps any pointed-to data alive. */
long async_task_submit(long priority, s_async_task *task, long category,
	async_work_callback callback, bool volatile *done);

/* Yields until done, updating sound between checks if requested. */
void async_wait_until_done(bool volatile *done, bool keeps_sound_running);

/* Runs the worker loop on the queue thread. */
unsigned long __stdcall async_thread_proc(void *unused);

/* Queue an open request and store the resulting handle in file. Failure leaves INVALID_HANDLE_VALUE.
   The open options are in async_file_tasks.h.

   Queued file operations return a task number. Sizes and offsets are in bytes.
   The worker uses the caller's pointers, so paths, buffers and outputs must remain valid until done. */
long async_open_queue_task(char const *path, dword access_flags, long disposition,
	dword file_flags, long category, long priority, s_file_handle *file, bool volatile *done);

/* Queue a read of size bytes from the file at offset into buffer. A failed seek or short read
   ends the task. The optional bytes_read receives the running total after each read and stays
   untouched if the first seek fails. */
long async_read_queue_task(s_file_handle file, void *buffer, dword size, dword offset,
	long category, long priority, dword *bytes_read, bool volatile *done);

/* Queue a write of size bytes from buffer to the file at offset. The last write reports the
   optional total in bytes_written. A short write counts toward that total and ends the task.
   A failed seek ends the task with the total still zero, even after earlier writes. */
long async_write_queue_task(s_file_handle file, void const *buffer, dword size, dword offset,
	s_file_write_flags flags, long category, long priority, dword *bytes_written, bool volatile *done);

/* Queues a copy of size bytes between the two file offsets through buffer.
   The buffer must hold the entire range. A short read ends the copy without writing that part.
   A short write ends it after adding the bytes written to the optional running total in bytes_copied. */
long async_copy_range_queue_task(s_file_handle source, s_file_handle destination, void *buffer, dword size,
	dword source_offset, dword destination_offset, long category, long priority,
	dword *bytes_copied, bool volatile *done);

/* Queues a task to shorten or extend the file to size bytes and returns the task number.
   The worker reports the result through success if supplied. */
long async_resize_queue_task(s_file_handle file, dword size, long category, long priority,
	bool *success, bool volatile *done);

/* Queue a task to open the named file and read as much as fits in buffer.
   Report the full file size. Reading just the prefix that fits counts as success.
   Both size and success are optional. */
long async_load_whole_queue_task(char const *path, void *buffer, dword buffer_size, long category,
	long priority, dword volatile *size, bool *success, bool volatile *done);

long async_close_queue_task(s_file_handle file, long category, long priority, bool volatile *done);

/* Queues a file size request and returns the task number. The call clears *size to zero.
   The worker writes the file size in bytes to *size, or NONE on failure. */
long async_size_queue_task(s_file_handle file, long category, long priority, dword *size, bool volatile *done);

/* Queues a task that requests a flush of the file's buffered data. It reports no flush errors. */
long async_flush_queue_task(s_file_handle file, long category, long priority, bool volatile *done);

/* Waits for the flush without reporting errors. */
void async_flush_file_blocking(s_file_handle file, long category);

/* Copies from the start of both files, waits and returns true if both handles are valid and all seeks,
   reads and writes succeed. An invalid handle or a failed seek, read or write returns false.
   A successful short write skips the rest of its block and still counts as success.
   A longer destination keeps its tail. */
bool async_copy_file(s_file_handle source, s_file_handle destination, long category);

#endif
