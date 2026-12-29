// @flags /O2 /Ob1 /arch:SSE /Gr
// The asynchronous task queue used by file operations and font loading. A single worker thread runs tasks in
// priority order. The free list and work list have separate locks.
// async_task_submit puts a task into the queue and async_work_loop, on the worker's thread, carries it out.

#include "base_definitions.h"
#include "async.h"
#include "map_copy_signal.h"
#include "sound_playback.h"
#include "port_differences.h"
#include <string.h>

enum
{
	k_async_node_index_bits = 8,
	k_async_node_index_mask = 0xff,
	k_async_worker_stack_bytes = 0x4000,
	k_async_worker_priority = 1 // for SetThreadPriority, not a task priority
};

s_async_globals async_globals;
s_job_node *g_async_current_task;

// Takes a task node from the free list, waiting until there is one.
// @retail 0x1208b0
s_job_node *async_task_node_allocate(void)
{
	s_job_node *node = NULL;

	do
	{
		WaitForSingleObject(async_globals.free_list_mutex, INFINITE);
		if (async_globals.free_list)
		{
			node = async_globals.free_list;
			async_globals.free_list = node->next;
			node->next = NULL;
		}
		ReleaseMutex(async_globals.free_list_mutex);
		if (!node)
			SwitchToThread();
	}
	while (!node);
	return node;
}

/* Inserts a task into the work list in priority order. Only a higher priority can displace the head, which
   may already be running. Starting at the second task, async_task_should_run_before also orders reads
   within a priority. The caller holds the list's mutex. */
// @retail 0x120900
void async_work_list_insert(s_job_node *node)
{
	long priority;
	s_async_insert_state state;
	memset(&state, 0, sizeof(state));
	s_job_node *previous = async_globals.work_list;

	if (!previous)
	{
		async_globals.work_list = node;
		node->next = previous;
		return;
	}
	priority = node->priority;
	if (priority > previous->priority)
	{
		node->next = previous;
		async_globals.work_list = node;
		return;
	}
	for (; previous->next; previous = previous->next)
	{
		s_job_node *next = previous->next;

		if (async_task_should_run_before(&state, node->callback, &node->task, priority,
			next->callback, &next->task, next->priority))
		{
			node->next = previous->next;
			previous->next = node;
			return;
		}
	}
	previous->next = node;
	node->next = NULL;
}

// Adds a filled node to the work list, assigns its task ID, wakes the worker and returns the ID.
// @retail 0x1209c0
long async_task_queue(s_job_node *node)
{
	long task_id;

	WaitForSingleObject(async_globals.work_list_mutex, INFINITE);
	async_work_list_insert(node);
	// The low 8 bits of a task ID are the node's index. The bits above count the tasks, so a reused node gets
	// a new ID.
	node->task_id = node - async_globals.nodes;
	node->task_id = (async_globals.task_id_counter << k_async_node_index_bits) | node->task_id;
	async_globals.task_id_counter++;
	task_id = node->task_id;
	ReleaseMutex(async_globals.work_list_mutex);
	{
		LONG previous_count = 0;
		ReleaseSemaphore(async_globals.work_semaphore, 1, &previous_count);
	}
	return task_id;
}

// Takes a task out of the work list and marks its node as unused, which makes its ID invalid.
// @retail 0x120a30
void async_task_unlink(s_job_node *node)
{
	WaitForSingleObject(async_globals.work_list_mutex, INFINITE);
	if (async_globals.work_list == node)
	{
		async_globals.work_list = node->next;
		node->task_id = NONE;
	}
	else
	{
		s_job_node *previous = async_globals.work_list;
		while (previous->next != node)
			previous = previous->next;
		previous->next = node->next;
		node->task_id = NONE;
	}
	ReleaseMutex(async_globals.work_list_mutex);
}

// Sets up the task lists, mutexes, semaphore and shared scratch buffer, then starts the worker thread.
// @retail 0x120a90
void async_queue_start(void)
{
	memset(async_globals.nodes, 0, sizeof(async_globals.nodes));
	for (long i = 0; i < k_async_node_count; i++)
	{
		async_globals.nodes[i].next = &async_globals.nodes[i + 1];
		async_globals.nodes[i].task_id = NONE;
	}
	async_globals.nodes[k_async_node_count - 1].next = NULL;
	async_globals.free_list = async_globals.nodes;
	async_globals.work_list = NULL;
	async_globals.free_list_mutex = CreateMutexA(NULL, FALSE, NULL);
	async_globals.work_list_mutex = CreateMutexA(NULL, FALSE, NULL);
	async_globals.work_semaphore = CreateSemaphoreA(NULL, 0, k_async_node_count, NULL);
	g_async_scratch_buffer.owner = NULL;
	g_async_scratch_buffer.buffer = g_async_scratch_buffer.storage;
	g_async_scratch_buffer.size = sizeof(g_async_scratch_buffer.storage);
	async_globals.thread = CreateThread(NULL, k_async_worker_stack_bytes, async_thread_proc, NULL, 0, NULL);
	SetThreadPriority(async_globals.thread, k_async_worker_priority);
}

// Tells whether a task of the category is still in the work list.
// @retail 0x120b50
bool async_category_has_tasks(long category)
{
	bool found = false;
	s_job_node *node;

	WaitForSingleObject(async_globals.work_list_mutex, INFINITE);
	for (node = async_globals.work_list; node; node = node->next)
	{
		if (node->category == category)
		{
			found = true;
			break;
		}
	}
	ReleaseMutex(async_globals.work_list_mutex);
	return found;
}

// Queues a copy of the task with its callback and returns the task's ID. Before that it clears the done flag
// and waits for a free node.
// @retail 0x120ba0
inline long async_task_submit(long priority, s_async_task *task, long category, async_work_callback callback, bool volatile *done)
{
	s_job_node *node;

	async_globals.tasks_added++;
	*done = false;
	node = async_task_node_allocate();
	node->task = *task;
	node->done = done;
	node->priority = priority;
	node->callback = callback;
	node->category = category;
	return async_task_queue(node);
}

// Counts all linked tasks, including the running task and briefly a task whose done flag is already set.
// @retail 0x120bf0
inline long async_count_pending_tasks(void)
{
	long count = 0;

	WaitForSingleObject(async_globals.work_list_mutex, INFINITE);
	for (s_job_node *node = async_globals.work_list; node; node = node->next)
		count++;
	ReleaseMutex(async_globals.work_list_mutex);
	return count;
}

__declspec(noreturn) void async_work_loop(void);

// Runs the callback of the first task on the work list each time the worker wakes. A task that needs
// another turn stays on the list so higher priorities can run first. Only the completion result sets
// the caller's done flag.
// @retail 0x120c40
void async_work_loop(void)
{
	for (;;)
	{
		s_job_node *node;
		long callback_result;

		WaitForSingleObject(async_globals.work_semaphore, INFINITE);
		WaitForSingleObject(async_globals.work_list_mutex, INFINITE);
		node = async_globals.work_list;
		ReleaseMutex(async_globals.work_list_mutex);
		g_async_current_task = node;
		callback_result = node->callback(&node->task);
		if (callback_result != _async_callback_continue)
		{
			if (callback_result == _async_callback_complete && node->done)
				*node->done = true;
			PORT_ONLY(if (node->category == _async_category_map_copy) port_copy_finished();) // for the loading screen
			async_task_unlink(node);
			WaitForSingleObject(async_globals.free_list_mutex, INFINITE);
			node->next = async_globals.free_list;
			async_globals.free_list = node;
			ReleaseMutex(async_globals.free_list_mutex);
		}
		else
		{
			LONG previous_count = 0;
			ReleaseSemaphore(async_globals.work_semaphore, 1, &previous_count);
		}
	}
}

// Runs the task queue's worker loop on the new thread. The loop never returns.
// @retail 0x120c30
unsigned long __stdcall async_thread_proc(void *unused)
{
	async_work_loop();
	return 0;
}

// Gives a queued task another priority and moves it to its new place in the work list.
// Returns true if it finds the task and false if the task is gone.
// @retail 0x120ce0
bool async_task_set_priority(long task_id, long priority)
{
	bool found = false;
	s_job_node *node;

	WaitForSingleObject(async_globals.work_list_mutex, INFINITE);
	// The low bits select the node. Compare the whole ID in case the node has been reused.
	node = &async_globals.nodes[task_id & k_async_node_index_mask];
	if (node->task_id == task_id)
	{
		if (async_globals.work_list == node)
		{
			async_globals.work_list = node->next;
		}
		else
		{
			s_job_node *previous = async_globals.work_list;
			while (previous->next != node)
				previous = previous->next;
			previous->next = node->next;
		}
		node->priority = priority;
		async_work_list_insert(node);
		found = true;
	}
	ReleaseMutex(async_globals.work_list_mutex);
	return found;
}

// Reads a done flag, which the worker thread can set at any time.
static __forceinline bool async_done_flag_read(bool volatile *done)
{
	return *done;
}

// Waits until the task's done flag is set. If keeps_sound_running is true, calls sound_system_update_while_waiting.
// @retail 0x120d50
inline void async_wait_until_done(bool volatile *done, bool keeps_sound_running)
{
	// The volatile done flag is read once before the loop test to match the original's code.
	if (!async_done_flag_read(done))
	{
		while (!*done)
		{
			SwitchToThread();
			if (keeps_sound_running)
				sound_system_update_while_waiting();
		}
	}
}
