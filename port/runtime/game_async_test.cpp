/* port/runtime/game_async_test.cpp: Tests the game's asynchronous task queue
   and file tasks against the runtime's threads, locks and files.
   Start at main. The first three tests cover the queue.
   The file tests begin with opened_by_a_task.

   test.py links the game's async.cpp, async_file_tasks.cpp and path helpers
   with the compiler layer's C runtime. The game files need its C headers too.
   A generated source file includes async.cpp to emit the two inline functions
   that async_file_tasks.cpp calls, async_task_submit and async_wait_until_done. */

#include "test.h"
#include "test_root.h"
#include "async.h"
#include "async_file_tasks.h"
#include "map_copy_signal.h"

/* what the queue needs from the rest of the game: the worker's scratch
   buffer (saved_game_file_tasks.cpp) and the idle call a waiting caller may make
   (sound_system_update_while_waiting) */
s_async_scratch_buffer g_async_scratch_buffer;
void sound_system_update_while_waiting(void)
{
}

/* Compare thread IDs to check that the worker runs the callback. */
static DWORD g_main_thread;
static DWORD volatile g_worker_thread;

/* tasks of the test's own */
static long volatile g_runs;
enum { task_count = 400 };
static int g_task_runs[task_count];
static long __stdcall count_task(s_async_task *task)
{
	g_worker_thread = GetCurrentThreadId();
	if (task->data[0] < task_count)
		g_task_runs[task->data[0]]++;
	g_runs++;
	return 1;
}

static long volatile g_passes;
static long __stdcall three_pass_task(s_async_task *task)
{
	return ++g_passes >= 3 ? 1 : 0;
}

static bool volatile g_gate_open;
static bool volatile g_gate_running;
static long __stdcall gate_task(s_async_task *task)
{
	g_gate_running = true;
	while (!g_gate_open)
		Sleep(1);
	return 1;
}

static long __stdcall slow_piece(s_async_task *task)
{
	Sleep(30);
	return 1;
}

static long g_order[8];
static long volatile g_order_count;
static long __stdcall record_task(s_async_task *task)
{
	g_order[g_order_count++] = (long)task->data[0];
	return 1;
}

/* Queues a task with its first word set and returns the task's id
   (async_task_submit, the game's own queueing call). The low 8 bits of an id
   are the index of the task's node. The bits above count the tasks queued
   before it, so they are 0 for the first one. */
static long queue(long priority, async_work_callback callback, long word, long category, bool volatile *done)
{
	s_async_task task;
	test_fill(&task, 0, sizeof(task));
	task.data[0] = (dword)word;
	return async_task_submit(priority, &task, category, callback, done);
}

/* Waits a limited time for a task's done flag. It calls the game's unbounded
   wait only once the flag is set, so a stuck queue fails the check. */
static bool wait_done(bool volatile *done)
{
	for (long i = 0; i < 5000 && !*done; i++)
		Sleep(1);
	if (*done)
		async_wait_until_done(done, false);
	return *done;
}

static byte g_data[0x50000];
static byte g_back[sizeof(g_data)];
enum { resized_bytes = 0x1000 };

static void check_worker_and_task_completion()
{
	bool volatile done = false;
	g_main_thread = GetCurrentThreadId();

	async_queue_start();
	TEST_CHECK("async.cpp", "async_queue_start makes the locks and the worker thread",
		async_globals.free_list_mutex != NULL && async_globals.work_list_mutex != NULL &&
		async_globals.work_semaphore != NULL && async_globals.thread != NULL);

	long id = queue(0, count_task, 0, 0, &done);
	async_wait_until_done(&done, true);
	TEST_CHECK("async.cpp", "a task runs and sets its done flag (async_wait_until_done waits for it)",
		done && g_runs == 1);
	TEST_CHECK("async.cpp", "on the worker thread, not the caller's",
		g_worker_thread != 0 && g_worker_thread != g_main_thread);
	TEST_CHECK("async.cpp", "the task id is the node's index under a counter", (id & 0xff) < k_async_node_count && (id >> 8) == 0);

	/* First let the frame deadline expire with no task queued. Then queue
	   a slow task in the map copy category so async.cpp signals port_copy_finished. */
	done = false;
	DWORD from = GetTickCount();
	/* Allow scheduling delays on a busy host, but catch a one-second poll
	   for either the 5 ms deadline or the 30 ms task. */
	const DWORD wait_limit = 500;
	port_copy_wait(&done, 5);
	DWORD waited = GetTickCount() - from;
	TEST_CHECK("async.cpp", "the next picture is due before the disk is ready",
		!done && waited >= 4 && waited < wait_limit);
	queue(0, slow_piece, 0, _async_category_map_copy, &done);
	from = GetTickCount();
	port_copy_wait(&done, 2000);
	TEST_CHECK("async.cpp", "the disk wakes the loading screen at once", done && GetTickCount() - from < wait_limit);
	wait_done(&done);

	/* a task that takes several passes (the callback returns 0 until done) */
	done = false;
	queue(0, three_pass_task, 0, 0, &done);
	TEST_CHECK("async.cpp", "a task that returns 0 runs again until it returns 1",
		wait_done(&done) && g_passes == 3);
}

/* Checks that record_task runs in priority order, with ties in queue order. It holds
   the worker in gate_task while it checks the categories of the queued tasks
   and raises the lowest priority. */
static void priorities()
{
	bool volatile gate_done = false, low_done = false, high_done = false;
	bool volatile first_tie_done = false, second_tie_done = false;
	queue(0, gate_task, 0, _async_category_fonts, &gate_done);
	for (long i = 0; i < 2000 && !g_gate_running; i++)
		Sleep(1);
	const bool held = g_gate_running;
	long low = queue(1, record_task, 1, _async_category_textures, &low_done);
	queue(5, record_task, 5, _async_category_textures, &high_done);
	queue(3, record_task, 3, _async_category_textures, &first_tie_done);
	queue(3, record_task, 33, _async_category_textures, &second_tie_done);
	TEST_CHECK("async.cpp", "async_category_has_tasks finds a queued task's category",
		async_category_has_tasks(_async_category_textures) && async_category_has_tasks(_async_category_fonts));
	TEST_CHECK("async.cpp", "async_task_set_priority moves a queued task to a new priority",
		async_task_set_priority(low, 4));
	g_gate_open = true;
	bool all = wait_done(&gate_done) && wait_done(&low_done) && wait_done(&high_done) &&
		wait_done(&first_tie_done) && wait_done(&second_tie_done);
	TEST_CHECK("async.cpp", "the held tasks all run", held && all && g_order_count == 4);
	TEST_CHECK("async.cpp", "higher priority first, equal priorities in queue order (async_task_should_run_before)",
		g_order[0] == 5 && g_order[1] == 1 && g_order[2] == 3 && g_order[3] == 33);
	/* a task sets its flag before the worker frees its node, which takes a moment on a busy PC */
	for (long i = 0; i < 2000 &&
		(async_category_has_tasks(_async_category_textures) || async_category_has_tasks(_async_category_fonts)); i++)
		Sleep(1);
	TEST_CHECK("async.cpp", "async_category_has_tasks finds none once they ran",
		!async_category_has_tasks(_async_category_textures) && !async_category_has_tasks(_async_category_fonts));
	TEST_CHECK("async.cpp", "async_task_set_priority refuses a finished task", !async_task_set_priority(low, 9));
}

/* Checks that 400 tasks run once each through a pool of 150 nodes.
   When all nodes are in use, async_task_node_allocate calls SwitchToThread
   until the worker frees one. */
static void more_tasks_than_nodes()
{
	static bool volatile flags[task_count];
	g_runs = 0;
	test_fill(g_task_runs, 0, sizeof(g_task_runs));
	for (long i = 0; i < task_count; i++)
		queue(0, count_task, i, 0, &flags[i]);
	bool all = true;
	for (long i = 0; i < task_count; i++)
		all = wait_done(&flags[i]) && all;
	for (long i = 0; i < task_count; i++)
		all = all && g_task_runs[i] == 1;
	TEST_CHECK("async.cpp", "400 tasks through 150 nodes all run once", all && g_runs == task_count);
}

/* ---- file tasks (async_file_tasks.cpp) ---- */

static s_file_handle opened_by_a_task()
{
	for (long i = 0; i < (long)sizeof(g_data); i++)
		g_data[i] = (byte)(i * 13 + 7);
	s_file_handle file;
	file.handle = INVALID_HANDLE_VALUE;
	bool volatile done = false;
	async_open_queue_task("z:\\async\\deep\\data.bin", _async_file_access_read | _async_file_access_write,
		_async_file_open_or_create_with_directories, 0, 0, 0, &file, &done);
	bool opened = wait_done(&done) && file.handle != INVALID_HANDLE_VALUE && file.handle != NULL;
	DWORD attributes = GetFileAttributesA("z:\\async\\deep");
	TEST_CHECK("async_file_tasks.cpp", "async_open_queue_task creates a file and its folders (disposition 4)",
		opened && attributes != 0xffffffff && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
	return file;
}

static void written_and_read(s_file_handle file)
{
	dword count = 0;
	bool volatile done = false;
	async_write_queue_task(file, g_data, sizeof(g_data), 0, s_file_write_flags(k_async_write_flush_flag), 0, 0, &count, &done);
	TEST_CHECK("async_file_tasks.cpp",
		"async_write_queue_task writes 0x50000 bytes in its 0x40000-byte steps, then flushes",
		wait_done(&done) && count == sizeof(g_data));

	dword size = 0;
	done = false;
	async_size_queue_task(file, 0, 0, &size, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_size_queue_task gives the size",
		wait_done(&done) && size == sizeof(g_data));

	done = false;
	count = 0;
	async_read_queue_task(file, g_back, sizeof(g_back), 0, 0, 0, &count, &done);
	bool same = wait_done(&done) && count == sizeof(g_back) && memcmp(g_back, g_data, count) == 0;
	TEST_CHECK("async_file_tasks.cpp", "async_read_queue_task reads it back at a position", same);

	done = false;
	count = 0;
	test_fill(g_back, 0, 0x100);
	async_read_queue_task(file, g_back, 0x100, sizeof(g_data) - 0x10, 0, 0, &count, &done);
	TEST_CHECK("async_file_tasks.cpp", "a read past the end ends with what there was",
		wait_done(&done) && count == 0x10 && memcmp(g_back, g_data + sizeof(g_data) - 0x10, count) == 0 &&
		test_bytes_equal((const char *)g_back + 0x10, 0xf0, 0));
}

static void resized_and_closed(s_file_handle file)
{
	bool success = false;
	bool volatile done = false;
	async_resize_queue_task(file, resized_bytes, 0, 0, &success, &done);
	dword size = 0;
	bool resize_done = wait_done(&done);
	done = false;
	async_size_queue_task(file, 0, 0, &size, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_resize_queue_task sets the size",
		resize_done && success && wait_done(&done) && size == resized_bytes);

	done = false;
	async_flush_queue_task(file, 0, 0, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_flush_queue_task", wait_done(&done));
	done = false;
	async_close_queue_task(file, 0, 0, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_close_queue_task closes the file",
		wait_done(&done) && GetFileSize(file.handle, NULL) == INVALID_FILE_SIZE);
}

/* Checks that the game reads a whole file by its path and reports a missing
   one as a failure. The file is the one that resized_and_closed shortened. It
   still holds the beginning of the original data. */
static void read_by_its_path()
{
	dword volatile whole = 0;
	bool success = false;
	bool volatile done = false;
	test_fill(g_back, 0, resized_bytes);
	async_load_whole_queue_task("z:\\async\\deep\\data.bin", g_back, sizeof(g_back), 0, 0, &whole, &success, &done);
	bool same = wait_done(&done) && success && whole == resized_bytes && memcmp(g_back, g_data, resized_bytes) == 0;
	TEST_CHECK("async_file_tasks.cpp", "async_load_whole_queue_task reads a whole file by its path", same);

	success = true;
	done = false;
	async_load_whole_queue_task("z:\\async\\missing.bin", g_back, sizeof(g_back), 0, 0, &whole, &success, &done);
	TEST_CHECK("async_file_tasks.cpp", "and reports a missing one as a failure", wait_done(&done) && !success);
}

int main()
{
	test_own_root();
	check_worker_and_task_completion();
	priorities();
	more_tasks_than_nodes();
	const s_file_handle file = opened_by_a_task();
	written_and_read(file);
	resized_and_closed(file);
	read_by_its_path();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
