/* port/runtime/game_async_test.cpp: the game's asynchronous task queue and
   its file tasks on the runtime. test.py links this with the game's
   async.cpp (150 task nodes on a free list and a work list, two mutexes, a
   semaphore and a worker thread: async_queue_start), async_file_tasks.cpp
   (create, write, read, size, set size, whole-file read, flush and close as
   tasks), string_append.cpp, file_reference_path.cpp and file_search.cpp
   (paths), compiled as the game's objects are, and the compiler layer's
   runtime (_chkstk). async.cpp's two
   inline calls that async_file_tasks.cpp uses (async_task_submit,
   async_wait_until_done) are emitted by a generated unit that includes async.cpp,
   as port/link.py does. Every check runs the game's code: its worker
   thread on the runtime's CreateThread, its locks on CreateMutexA and
   CreateSemaphoreA, its file tasks on the runtime's files. The game files
   include <string.h>, so this test needs the compiler layer's C headers. */

#include "test.h"
#include "test_root.h"
#include "async.h"

/* what the queue needs from the rest of the game: the worker's scratch
   buffer (saved_game_file_tasks.cpp) and the idle call a waiting caller may make
   (sound_system_update_while_waiting) */
s_async_scratch_buffer g_async_scratch_buffer;
static long volatile g_idle_calls;
void sound_system_update_while_waiting(void)
{
	g_idle_calls++;
}

/* async.cpp's calls this test makes */
void async_queue_start(void);
bool async_task_set_priority(long job, long priority);

/* the game's handles, for a check against the main thread */
static DWORD g_main_thread;
static DWORD volatile g_worker_thread;

/* tasks of the test's own */
static long volatile g_runs;
static long __stdcall count_task(s_async_task *task)
{
	g_worker_thread = GetCurrentThreadId();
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

/* queues a task with its first word set (async_task_submit, the game's own
   queueing call) */
static long queue(long priority, async_work_callback callback, long word, long category, bool volatile *done)
{
	s_async_task task;
	test_fill(&task, 0, sizeof(task));
	task.data[0] = (dword)word;
	return async_task_submit(priority, &task, category, callback, done);
}

/* waits for a done flag as the game does (async_wait_until_done), at most a few
   seconds: a stuck queue fails the check instead of hanging the test */
static bool wait_done(bool volatile *done)
{
	for (long i = 0; i < 5000 && !*done; i++)
		Sleep(1);
	if (*done)
		async_wait_until_done(done, false);
	return *done;
}

static byte g_data[0x50000];
static byte g_back[0x50000];

static void one_task()
{
	bool volatile done = false;
	g_main_thread = GetCurrentThreadId();

	async_queue_start();
	TEST_CHECK("async.cpp", "async_queue_start makes the locks and the worker thread",
		async_globals.free_list_mutex != NULL && async_globals.work_list_mutex != NULL && async_globals.work_semaphore != NULL && async_globals.thread != NULL);

	long id = queue(0, count_task, 0, 0, &done);
	async_wait_until_done(&done, true);
	TEST_CHECK("async.cpp", "a task runs and sets its done flag (async_wait_until_done waits for it)", done && g_runs == 1);
	TEST_CHECK("async.cpp", "on the worker thread, not the caller's", g_worker_thread != 0 && g_worker_thread != g_main_thread);
	TEST_CHECK("async.cpp", "the task id is the node's index under a counter", (id & 0xff) < 150 && (id >> 8) == 0);

	/* The loading screen can wake for either the picture or the disk. */
	done = false;
	DWORD from = GetTickCount();
	port_copy_wait(&done, 5);
	TEST_CHECK("async.cpp", "the next picture is due before the disk is ready", !done && GetTickCount() - from >= 4);
	queue(0, slow_piece, 0, 1, &done);
	from = GetTickCount();
	port_copy_wait(&done, 2000);
	TEST_CHECK("async.cpp", "the disk wakes the loading screen at once", done && GetTickCount() - from < 1500);
	wait_done(&done);

	/* a task that takes several passes (the callback returns 0 until done) */
	done = false;
	queue(0, three_pass_task, 0, 0, &done);
	TEST_CHECK("async.cpp", "a task that returns 0 runs again until it returns 1", wait_done(&done) && g_passes == 3);
}

/* the category search too; a task holds the worker meanwhile */
static void priorities()
{
	bool volatile gate_done = false, a = false, b = false, c = false, d = false;
	queue(0, gate_task, 0, 7, &gate_done);
	for (long i = 0; i < 2000 && !g_gate_running; i++)
		Sleep(1);
	long low = queue(1, record_task, 1, 3, &a);
	queue(5, record_task, 5, 3, &b);
	queue(3, record_task, 3, 3, &c);
	queue(3, record_task, 33, 3, &d);
	TEST_CHECK("async.cpp", "async_category_has_tasks finds a queued task's category", async_category_has_tasks(3) && async_category_has_tasks(7));
	TEST_CHECK("async.cpp", "async_task_set_priority moves a queued task to a new priority", async_task_set_priority(low, 4));
	g_gate_open = true;
	bool all = wait_done(&gate_done) && wait_done(&a) && wait_done(&b) && wait_done(&c) && wait_done(&d);
	TEST_CHECK("async.cpp", "the held tasks all run", all && g_order_count == 4);
	TEST_CHECK("async.cpp", "higher priority first, equal priorities in queue order (async_task_should_run_before)",
		g_order[0] == 5 && g_order[1] == 1 && g_order[2] == 3 && g_order[3] == 33);
	/* a task sets its flag before the worker frees its node, which takes a moment on a busy PC */
	for (long i = 0; i < 2000 && (async_category_has_tasks(3) || async_category_has_tasks(7)); i++)
		Sleep(1);
	TEST_CHECK("async.cpp", "async_category_has_tasks finds none once they ran", !async_category_has_tasks(3) && !async_category_has_tasks(7));
	TEST_CHECK("async.cpp", "async_task_set_priority refuses a finished task", !async_task_set_priority(low, 9));
}

/* async_task_node_allocate waits (SwitchToThread) until the worker frees one */
static void more_tasks_than_nodes()
{
	static bool volatile flags[400];
	g_runs = 0;
	for (long i = 0; i < 400; i++)
		queue(0, count_task, i, 0, &flags[i]);
	bool all = true;
	for (long i = 0; i < 400; i++)
		all = wait_done(&flags[i]) && all;
	TEST_CHECK("async.cpp", "400 tasks through 150 nodes all run once", all && g_runs == 400);
}

/* ---- file tasks (async_file_tasks.cpp) ---- */

static s_file_handle opened_by_a_task()
{
	for (long i = 0; i < (long)sizeof(g_data); i++)
		g_data[i] = (byte)(i * 13 + 7);
	s_file_handle file;
	file.handle = INVALID_HANDLE_VALUE;
	bool volatile done = false;
	async_open_queue_task("z:\\async\\deep\\data.bin", 3, 4, 0, 0, 0, &file, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_open_queue_task creates a file and its folders (disposition 4)",
		wait_done(&done) && file.handle != INVALID_HANDLE_VALUE && file.handle != NULL &&
		(GetFileAttributesA("z:\\async\\deep") & FILE_ATTRIBUTE_DIRECTORY) != 0);
	return file;
}

static void written_and_read(s_file_handle file)
{
	dword count = 0;
	bool volatile done = false;
	async_write_queue_task(file, g_data, sizeof(g_data), 0, s_file_write_flags(1), 0, 0, &count, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_write_queue_task writes 0x50000 bytes in its 0x40000-byte steps, then flushes",
		wait_done(&done) && count == sizeof(g_data));

	dword size = 0;
	done = false;
	async_size_queue_task(file, 0, 0, &size, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_size_queue_task gives the size", wait_done(&done) && size == sizeof(g_data));

	done = false;
	count = 0;
	async_read_queue_task(file, g_back, sizeof(g_back), 0, 0, 0, &count, &done);
	bool same = wait_done(&done) && count == sizeof(g_back);
	for (long i = 0; same && i < (long)sizeof(g_back); i++)
		same = g_back[i] == g_data[i];
	TEST_CHECK("async_file_tasks.cpp", "async_read_queue_task reads it back at a position", same);

	done = false;
	count = 0;
	async_read_queue_task(file, g_back, 0x100, sizeof(g_data) - 0x10, 0, 0, &count, &done);
	TEST_CHECK("async_file_tasks.cpp", "a read past the end ends with what there was", wait_done(&done) && count == 0x10 && g_back[0] == g_data[sizeof(g_data) - 0x10]);
}

static void resized_and_closed(s_file_handle file)
{
	bool success = false;
	bool volatile done = false;
	async_resize_queue_task(file, 0x1000, 0, 0, &success, &done);
	dword size = 0;
	bool size_done = wait_done(&done);
	done = false;
	async_size_queue_task(file, 0, 0, &size, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_resize_queue_task sets the size", size_done && success && wait_done(&done) && size == 0x1000);

	done = false;
	async_flush_file(file, 0, 0, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_flush_file", wait_done(&done));
	done = false;
	async_close_queue_task(file, 0, 0, &done);
	TEST_CHECK("async_file_tasks.cpp", "async_close_queue_task closes the file", wait_done(&done) && GetFileSize(file.handle, NULL) == 0xFFFFFFFF);
}

/* DATA.BIN has the first 0x1000 bytes that written_and_read wrote */
static void read_by_its_path()
{
	dword volatile whole = 0;
	bool success = false;
	bool volatile done = false;
	test_fill(g_back, 0, 0x1000);
	async_load_whole_queue_task("z:\\async\\deep\\data.bin", g_back, sizeof(g_back), 0, 0, &whole, &success, &done);
	bool same = wait_done(&done) && success && whole == 0x1000;
	for (long i = 0; same && i < 0x1000; i++)
		same = g_back[i] == g_data[i];
	TEST_CHECK("async_file_tasks.cpp", "async_load_whole_queue_task reads a whole file by its path", same);

	success = true;
	done = false;
	async_load_whole_queue_task("z:\\async\\missing.bin", g_back, sizeof(g_back), 0, 0, &whole, &success, &done);
	TEST_CHECK("async_file_tasks.cpp", "and reports a missing one as a failure", wait_done(&done) && !success);
}

int main()
{
	test_own_root();
	one_task();
	priorities();
	more_tasks_than_nodes();
	const s_file_handle file = opened_by_a_task();
	written_and_read(file);
	resized_and_closed(file);
	read_by_its_path();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
