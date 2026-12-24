// @flags /O2 /Gr
/* Asynchronous tasks that run any function, with a copy of its parameters, on the worker thread of the
   task queue (async.cpp). */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "async.h"

s_job_node *async_task_node_allocate(void);

// The callback of a work task: runs the work function, whose result tells whether the task has finished.
// @retail 0x1a17b0
PRIVATE long __stdcall async_task_execute_work(s_async_task *task)
{
	return task->work.callback(task, task->work.parameters, task->work.parameters_size);
}

/* Queues a work function with a copy of its parameters and returns the task's number. Parameters of more than
   35 bytes do not fit: then nothing is queued and the result is undefined, as in the original. */
// @retail 0x1a17d0
long async_task_add_work(async_task_work_function callback, long parameters_size, void *parameters, long priority, bool volatile *done)
{
	// Written this way to match the original's code.
	struct { s_async_task task; long unused; } frame;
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
		node->category = 0;
		result = async_task_queue(node);
	}
	return result;
}
