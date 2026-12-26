// @flags /O2 /Gr
/* Runs a callback on the worker thread in async.cpp. The queue copies up to 35 bytes of parameters.
   The caller must keep anything those parameters point to alive until the task finishes. */

#include "base_definitions.h"
#include <string.h>
#include "async.h"

// Calls the work function with the task's copy of its parameters and returns its result to the worker.
// Only a return of 1 tells the worker to set done. Zero keeps the task in the queue.
// @retail 0x1a17b0
PRIVATE long __stdcall async_task_execute_work(s_async_task *task)
{
	return task->work.callback(task, task->work.parameters, task->work.parameters_size);
}

// Queues a work function with a copy of its parameters and returns the task number.
// As in the original, oversized parameters leave done untouched and return an uninitialized task number.
// @retail 0x1a17d0
long async_task_add_work(async_task_work_function callback, long parameters_size, void *parameters, long priority,
	bool volatile *done)
{
	// Keep the extra word in the stack frame to match the original's code.
	struct
	{
		s_async_task task;
		long unused;
	} frame;
	s_async_task &task = frame.task;
	long result;

	memset(&task, 0, sizeof(task));
	if (parameters_size <= sizeof(task.work.parameters))
	{
		task.work.callback = callback;
		memcpy(task.work.parameters, parameters, parameters_size);
		task.work.parameters_size = (char)parameters_size;

		async_globals.tasks_added++;
		*done = false;
		s_job_node *node = async_task_node_allocate();
		node->task = task;
		node->done = done;
		node->priority = priority;
		node->callback = async_task_execute_work;
		// Generic work shares the queue category used for map slots, even for saved games.
		node->category = _async_category_map_slots;
		result = async_task_queue(node);
	}
	return result;
}
