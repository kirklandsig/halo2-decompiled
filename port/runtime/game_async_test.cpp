/* port/runtime/game_async_test.cpp: the game's asynchronous task queue and
   its file tasks on the runtime. test.py links this with the game's
   async.cpp (150 task nodes on a free list and a work list, two mutexes, a
   semaphore and a worker thread: function_120a90), unknown_1a08d0.cpp
   (create, write, read, size, set size, whole-file read, flush and close as
   tasks), string_append.cpp, file_reference_path.cpp and unknown_136770.cpp
   (paths), compiled as the game's objects are, and the compiler layer's
   runtime (_chkstk). async.cpp's two
   inline calls that unknown_1a08d0.cpp uses (function_120ba0,
   function_120d50) are emitted by a generated unit that includes async.cpp,
   as lane 7's link does. Every check runs the game's code: its worker
   thread on the runtime's CreateThread, its locks on CreateMutexA and
   CreateSemaphoreA, its file tasks on the runtime's files. The game files
   include <string.h>, so this test needs the compiler layer's C headers. */

#include "test.h"
#include "test_root.h"
#include "async.h"

/* what the queue needs from the rest of the game: the worker's scratch
   buffer (unknown_2accd0.cpp) and the idle call a waiting caller may make
   (function_125d60) */
s_thread_stack g_4fa0c8;
static long volatile g_idle_calls;
void function_125d60(void)
{
	g_idle_calls++;
}

/* async.cpp's calls this test makes */
void function_120a90(void);
bool function_120ce0(long job, long priority);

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

static long g_order[8];
static long volatile g_order_count;
static long __stdcall record_task(s_async_task *task)
{
	g_order[g_order_count++] = (long)task->data[0];
	return 1;
}

/* queues a task with its first word set (function_120ba0, the game's own
   queueing call) */
static long queue(long priority, async_work_callback callback, long word, long category, bool volatile *done)
{
	s_async_task task;
	test_fill(&task, 0, sizeof(task));
	task.data[0] = (dword)word;
	return function_120ba0(priority, &task, category, callback, done);
}

/* waits for a done flag as the game does (function_120d50), at most a few
   seconds: a stuck queue fails the check instead of hanging the test */
static bool wait_done(bool volatile *done)
{
	for (long i = 0; i < 5000 && !*done; i++)
		Sleep(1);
	if (*done)
		function_120d50(done, false);
	return *done;
}

static byte g_data[0x50000];
static byte g_back[0x50000];

int main()
{
	test_own_root();
	bool volatile done = false;
	g_main_thread = GetCurrentThreadId();

	function_120a90();
	TEST_CHECK("async.cpp", "function_120a90 makes the locks and the worker thread",
		async_globals.free_list_mutex != NULL && async_globals.work_list_mutex != NULL && async_globals.work_semaphore != NULL && async_globals.thread != NULL);

	/* one task */
	long id = queue(0, count_task, 0, 0, &done);
	function_120d50(&done, true);
	TEST_CHECK("async.cpp", "a task runs and sets its done flag (function_120d50 waits for it)", done && g_runs == 1);
	TEST_CHECK("async.cpp", "on the worker thread, not the caller's", g_worker_thread != 0 && g_worker_thread != g_main_thread);
	TEST_CHECK("async.cpp", "the task id is the node's index under a counter", (id & 0xff) < 150 && (id >> 8) == 0);

	/* a task that takes several passes (the callback returns 0 until done) */
	done = false;
	queue(0, three_pass_task, 0, 0, &done);
	TEST_CHECK("async.cpp", "a task that returns 0 runs again until it returns 1", wait_done(&done) && g_passes == 3);

	/* priorities and the category search, with the worker held by a task */
	{
		bool volatile gate_done = false, a = false, b = false, c = false, d = false;
		queue(0, gate_task, 0, 7, &gate_done);
		for (long i = 0; i < 2000 && !g_gate_running; i++)
			Sleep(1);
		long low = queue(1, record_task, 1, 3, &a);
		queue(5, record_task, 5, 3, &b);
		queue(3, record_task, 3, 3, &c);
		queue(3, record_task, 33, 3, &d);
		TEST_CHECK("async.cpp", "function_120b50 finds a queued task's category", function_120b50(3) && function_120b50(7));
		TEST_CHECK("async.cpp", "function_120ce0 moves a queued task to a new priority", function_120ce0(low, 4));
		g_gate_open = true;
		bool all = wait_done(&gate_done) && wait_done(&a) && wait_done(&b) && wait_done(&c) && wait_done(&d);
		TEST_CHECK("async.cpp", "the held tasks all run", all && g_order_count == 4);
		TEST_CHECK("async.cpp", "higher priority first, equal priorities in queue order (async_task_should_run_before)",
			g_order[0] == 5 && g_order[1] == 1 && g_order[2] == 3 && g_order[3] == 33);
		/* a task sets its flag before the worker frees its node: up to 2 s
		   for the worker to free the last one (one run of 2026-12-15 under
		   Wine on a loaded host found a node still held) */
		for (long i = 0; i < 2000 && (function_120b50(3) || function_120b50(7)); i++)
			Sleep(1);
		TEST_CHECK("async.cpp", "function_120b50 finds none once they ran", !function_120b50(3) && !function_120b50(7));
		TEST_CHECK("async.cpp", "function_120ce0 refuses a finished task", !function_120ce0(low, 9));
	}

	/* more tasks than nodes: function_1208b0 waits (SwitchToThread) until
	   the worker frees one */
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

	/* file tasks (unknown_1a08d0.cpp) */
	for (long i = 0; i < (long)sizeof(g_data); i++)
		g_data[i] = (byte)(i * 13 + 7);
	s_file_handle file;
	file.handle = INVALID_HANDLE_VALUE;
	done = false;
	function_1a0b40("z:\\async\\deep\\data.bin", 3, 4, 0, 0, 0, &file, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a0b40 creates a file and its folders (disposition 4)",
		wait_done(&done) && file.handle != INVALID_HANDLE_VALUE && file.handle != NULL &&
		(GetFileAttributesA("z:\\async\\deep") & FILE_ATTRIBUTE_DIRECTORY) != 0);

	dword count = 0;
	done = false;
	function_1a1050(file, g_data, sizeof(g_data), 0, s_file_write_flags(1), 0, 0, &count, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a1050 writes 0x50000 bytes in its 0x40000-byte steps, then flushes",
		wait_done(&done) && count == sizeof(g_data));

	dword size = 0;
	done = false;
	function_1a15f0(file, 0, 0, &size, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a15f0 gives the size", wait_done(&done) && size == sizeof(g_data));

	done = false;
	count = 0;
	function_1a0f10(file, g_back, sizeof(g_back), 0, 0, 0, &count, &done);
	bool same = wait_done(&done) && count == sizeof(g_back);
	for (long i = 0; same && i < (long)sizeof(g_back); i++)
		same = g_back[i] == g_data[i];
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a0f10 reads it back at a position", same);

	done = false;
	count = 0;
	function_1a0f10(file, g_back, 0x100, sizeof(g_data) - 0x10, 0, 0, &count, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "a read past the end ends with what there was", wait_done(&done) && count == 0x10 && g_back[0] == g_data[sizeof(g_data) - 0x10]);

	bool success = false;
	done = false;
	function_1a1310(file, 0x1000, 0, 0, &success, &done);
	size = 0;
	bool size_done = wait_done(&done);
	done = false;
	function_1a15f0(file, 0, 0, &size, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a1310 sets the size", size_done && success && wait_done(&done) && size == 0x1000);

	done = false;
	async_flush_file(file, 0, 0, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "async_flush_file", wait_done(&done));
	done = false;
	function_1a1550(file, 0, 0, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a1550 closes the file", wait_done(&done) && GetFileSize(file.handle, NULL) == 0xFFFFFFFF);

	dword volatile whole = 0;
	success = false;
	done = false;
	test_fill(g_back, 0, 0x1000);
	function_1a1480("z:\\async\\deep\\data.bin", g_back, sizeof(g_back), 0, 0, &whole, &success, &done);
	same = wait_done(&done) && success && whole == 0x1000;
	for (long i = 0; same && i < 0x1000; i++)
		same = g_back[i] == g_data[i];
	TEST_CHECK("unknown_1a08d0.cpp", "function_1a1480 reads a whole file by its path", same);

	success = true;
	done = false;
	function_1a1480("z:\\async\\missing.bin", g_back, sizeof(g_back), 0, 0, &whole, &success, &done);
	TEST_CHECK("unknown_1a08d0.cpp", "and reports a missing one as a failure", wait_done(&done) && !success);

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
