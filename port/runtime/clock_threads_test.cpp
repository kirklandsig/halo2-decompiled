/* Test the clock and thread calls through the game's declarations.
   Check that the tick count, performance counter and time stamp counter
   advance at their expected rates. Check that a thread runs and that each
   thread has its own last error.
   The queue follows async.cpp. It uses two mutexes, a semaphore that counts
   queued tasks and a worker that waits with INFINITE. Check that the worker
   reports the expected number of tasks and the sum of their values.

   Start at main for the order of the checks. For the queue, read fill_queue
   to see how the main thread posts tasks and worker to see how it takes them. */

#include "test.h"
#include "test_root.h"

/* the game declares these itself (physlib_processor_clock.cpp, physlib_debug_writer.cpp) */
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);
extern "C" void __stdcall OutputDebugStringA(char const *text);

/* ---- async.cpp's queue, in small ---- */

enum { worker_stack_bytes = 0x4000, task_count = 100, semaphore_maximum = 150, counter_increments = 100000 };

static HANDLE g_list_mutex;
static HANDLE g_count_mutex;
static HANDLE g_work_semaphore;
static HANDLE g_worker;
static volatile long g_queued[task_count];
static volatile long g_queue_head;
static volatile long g_queue_tail;
static volatile long g_done_sum;
static volatile long g_done_count;
static volatile long g_shared_counter;
static volatile DWORD g_worker_thread_id;

/* Both threads take the same mutex for each increment so neither can lose an update. */
static void increment_shared_counter()
{
	for (long i = 0; i < counter_increments; i++)
	{
		WaitForSingleObject(g_count_mutex, INFINITE);
		g_shared_counter = g_shared_counter + 1;
		ReleaseMutex(g_count_mutex);
	}
}

static unsigned long __stdcall worker(void *parameter)
{
	long stop_after = (long)parameter;
	g_worker_thread_id = GetCurrentThreadId();
	for (;;)
	{
		long value;
		WaitForSingleObject(g_work_semaphore, INFINITE);
		/* The first post publishes the handle. Both threads may then
		   call SetThreadPriority on it at the same time. */
		if (!g_queue_head)
			SetThreadPriority(g_worker, 0);
		WaitForSingleObject(g_list_mutex, INFINITE);
		value = g_queued[g_queue_head++];
		ReleaseMutex(g_list_mutex);
		WaitForSingleObject(g_count_mutex, INFINITE);
		g_done_sum += value;
		g_done_count++;
		ReleaseMutex(g_count_mutex);
		if (g_done_count == stop_after)
			break;
	}
	increment_shared_counter();
	return 0;
}

static unsigned long __stdcall error_thread(void *parameter)
{
	SetLastError(0x1234);
	*(DWORD *)parameter = GetLastError();
	return 0;
}

/* the processor's time stamp counter as the game reads it: on x86 in an assembly block, on others by the runtime's call */
#ifndef __i386__
extern "C" unsigned __int64 __cdecl port_time_stamp(void) PORT_C_LABEL("port_time_stamp");
static __int64 time_stamp(void)
{
	return (__int64)port_time_stamp();
}
#else
static __int64 time_stamp(void)
{
	unsigned long low, high;
	__asm
	{
		rdtsc
		mov low, eax
		mov high, edx
	}
	return (__int64)(((unsigned __int64)high << 32) | low);
}

/* Return true if the time stamp read preserves the four registers tested,
   the carry flag, a value on the x87 stack and a vector.
   The port calls port_time_stamp_in_place immediately after rdtsc.
   That call must preserve everything except edx and eax.
   The block sets the carry flag before the read and stores it in carry,
   as all ones if it was kept. It stores the x87 value 1.0 in one, whose
   bits are then 0x3f800000.
   The assembly uses static storage because the compiler may use a register
   that the block changes to address a local variable. */
static unsigned long before[4] = { 0x11111111, 0x22222222, 0x33333333, 0x44444444 }, after[4], carry, one;
static float vector[4] = { 1.5f, -2.25f, 1.0e10f, -0.0f }, kept[4];

static bool time_stamp_keeps_registers(void)
{
	bool same = true;

	__asm
	{
		push ebx
		push esi
		push edi
		movups xmm7, vector
		mov ebx, before
		mov ecx, before + 4
		mov esi, before + 8
		mov edi, before + 12
		fld1
		stc
		rdtsc
		sbb eax, eax
		mov carry, eax
		mov after, ebx
		mov after + 4, ecx
		mov after + 8, esi
		mov after + 12, edi
		fstp dword ptr one
		movups kept, xmm7
		pop edi
		pop esi
		pop ebx
	}
	for (long i = 0; i < 4; i++)
		same = same && after[i] == before[i] && ((unsigned long *)kept)[i] == ((unsigned long *)vector)[i];
	return same && carry == 0xffffffff && one == 0x3f800000;
}
#endif

/* GetTickCount: moves forward by the time slept */
static void test_tick_count()
{
	/* Unsigned subtraction gives the elapsed ticks even when the counter wraps.
	   Two consecutive reads must be less than half a 32-bit cycle apart. */
	const DWORD largest_forward_tick_delta = 0x7fffffff;
	DWORD previous = GetTickCount();
	bool forward = true;
	for (long i = 0; i < 100000; i++)
	{
		DWORD now = GetTickCount();
		if (now - previous > largest_forward_tick_delta)
			forward = false;
		previous = now;
	}
	TEST_CHECK("GetTickCount", "never moves back", forward);
	DWORD before = GetTickCount();
	Sleep(100);
	DWORD elapsed = GetTickCount() - before;
	TEST_CHECK("GetTickCount", "counts milliseconds (100 ms sleep)", elapsed >= 99 && elapsed < 2000);
	TEST_CHECK("Sleep", "sleeps at least the time asked", elapsed >= 99);
}

/* the performance counter: forward, at the frequency's rate */
static void test_performance_counter()
{
	__int64 frequency = 0, start = 0, end = 0;
	TEST_CHECK("QueryPerformanceFrequency", "succeeds", QueryPerformanceFrequency(&frequency) != 0);
	TEST_CHECK("QueryPerformanceFrequency", "is positive", frequency > 0);
	TEST_CHECK("QueryPerformanceCounter", "succeeds", QueryPerformanceCounter(&start) != 0);
	Sleep(50);
	QueryPerformanceCounter(&end);
	/* no 64-bit division: on the Microsoft target it calls a compiler
	   helper this test can do without */
	__int64 ticks = end - start;
	TEST_CHECK("QueryPerformanceCounter", "counts at the frequency (50 ms sleep)",
		ticks * 1000 >= frequency * 49 && ticks < frequency * 2);
}

/* Check the time stamp counter against the game's rate of 733,333,333 ticks a second. One pair of performance
   counter readings lies between the time stamp readings and one surrounds them. Allow one microsecond on either
   side of these bounds, however long the sleep takes. */
static void test_time_stamp()
{
	__int64 frequency, outer[2], inner[2], stamps[2];
	bool forward = true;

	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&outer[0]);
	stamps[0] = time_stamp();
	QueryPerformanceCounter(&inner[0]);
	Sleep(100);
	QueryPerformanceCounter(&inner[1]);
	stamps[1] = time_stamp();
	QueryPerformanceCounter(&outer[1]);
	double const counted = (double)(stamps[1] - stamps[0]) / 733333333.0, step = 0.000001;
	double const least = (double)(inner[1] - inner[0]) / (double)frequency;
	double const most = (double)(outer[1] - outer[0]) / (double)frequency;
	printf("a wait of %.6f to %.6f seconds counts as %.6f by the time stamp counter\n", least, most, counted);
	TEST_CHECK("rdtsc", "counts at the console's rate (100 ms sleep)", counted >= least - step && counted <= most + step);
	for (long i = 0; i < 100000; i++)
	{
		__int64 now = time_stamp();
		forward = forward && now >= stamps[1];
		stamps[1] = now;
	}
	TEST_CHECK("rdtsc", "never moves back", forward);
#ifdef __i386__
	TEST_CHECK("rdtsc", "leaves the other registers and the flags as they were", time_stamp_keeps_registers());
#endif
}

static void test_calls_that_return()
{
	SwitchToThread();
	TEST_CHECK("SwitchToThread", "returns", true);
	Sleep(0);
	TEST_CHECK("Sleep", "Sleep(0) returns", true);
	OutputDebugStringA("clock_threads_test: debug output line\n");
	TEST_CHECK("OutputDebugStringA", "returns", true);
}

/* Queue the tasks and return the sum the worker should report. */
static long fill_queue(HANDLE thread)
{
	long expected = 0;
	bool counts_right = true;
	for (long i = 0; i < task_count; i++)
	{
		LONG previous_count = -1;
		WaitForSingleObject(g_list_mutex, INFINITE);
		g_queued[g_queue_tail++] = i + 1;
		ReleaseMutex(g_list_mutex);
		ReleaseSemaphore(g_work_semaphore, 1, &previous_count);
		if (!i)
		{
			SetLastError(0);
			SetThreadPriority(thread, 1);
			TEST_CHECK("SetThreadPriority", "both threads may set the worker's priority", GetLastError() == 0);
		}
		/* At most the i earlier posts can still be pending. */
		if (previous_count < 0 || previous_count > i)
			counts_right = false;
		expected += i + 1;
	}
	TEST_CHECK("ReleaseSemaphore", "reports the count before", counts_right);
	return expected;
}

/* Poll the worker's completed task count and check it and the sum of the task values.
   Stop polling when all tasks are done or 10 seconds have elapsed.
   Each poll waits for the count mutex without a time limit.
   Call SwitchToThread between polls as the game does when it checks
   a task's done flag. */
static void wait_for_queue(long expected)
{
	DWORD start = GetTickCount();
	long done, sum;
	do
	{
		WaitForSingleObject(g_count_mutex, INFINITE);
		done = g_done_count;
		sum = g_done_sum;
		ReleaseMutex(g_count_mutex);
		if (done == task_count)
			break;
		SwitchToThread();
	} while (GetTickCount() - start < 10000);
	TEST_CHECK("WaitForSingleObject", "a semaphore wait takes each task once", done == task_count && sum == expected);
	TEST_CHECK("ReleaseSemaphore", "wakes the waiting thread", done == task_count);
}

/* Check the previous count reported for a release when the semaphore is full.
   Check that a thread gets an error if it releases a mutex it does not own. */
static void test_refused_releases(HANDLE full_semaphore)
{
	LONG previous_count = -1;
	SetLastError(0);
	ReleaseSemaphore(full_semaphore, 1, &previous_count);
	bool refused = previous_count == 1 && GetLastError() != 0;
	WaitForSingleObject(full_semaphore, 0);
	ReleaseSemaphore(full_semaphore, 1, &previous_count);
	TEST_CHECK("ReleaseSemaphore", "a release past the maximum is refused", refused && previous_count == 0);

	SetLastError(0);
	ReleaseMutex(g_count_mutex);
	TEST_CHECK("ReleaseMutex", "reports a release without ownership", GetLastError() != 0);
}

/* Check that the worker processes the queued tasks and that the mutex
   protects a counter both threads increment. Also check thread IDs,
   refused releases and handle closure. The worker function takes tasks
   from the queue as the game's worker does. */
static void test_queue()
{
	DWORD main_id = GetCurrentThreadId();
	TEST_CHECK("GetCurrentThreadId", "is not 0", main_id != 0);
	TEST_CHECK("GetCurrentThreadId", "is the same twice in a thread", main_id == GetCurrentThreadId());

	g_list_mutex = CreateMutexA(NULL, FALSE, NULL);
	g_count_mutex = CreateMutexA(NULL, FALSE, NULL);
	g_work_semaphore = CreateSemaphoreA(NULL, 0, semaphore_maximum, NULL);
	TEST_CHECK("CreateMutexA", "gives a handle", g_list_mutex != NULL && g_list_mutex != INVALID_HANDLE_VALUE && g_count_mutex != NULL);
	TEST_CHECK("CreateSemaphoreA", "gives a handle", g_work_semaphore != NULL && g_work_semaphore != INVALID_HANDLE_VALUE);

	HANDLE thread = CreateThread(NULL, worker_stack_bytes, worker, (void *)task_count, 0, NULL);
	TEST_CHECK("CreateThread", "gives a handle", thread != NULL && thread != INVALID_HANDLE_VALUE);
	g_worker = thread;
	wait_for_queue(fill_queue(thread));
	increment_shared_counter();
	WaitForSingleObject(thread, INFINITE);
	TEST_CHECK("WaitForSingleObject", "a thread wait returns when it ends", true);
	TEST_CHECK("ReleaseMutex", "the mutex keeps two threads apart", g_shared_counter == 2 * counter_increments);
	TEST_CHECK("CreateThread", "runs the routine with its parameter", g_done_count == task_count);
	TEST_CHECK("GetCurrentThreadId", "differs between threads", g_worker_thread_id != 0 && g_worker_thread_id != main_id);
	HANDLE full_semaphore = CreateSemaphoreA(NULL, 1, 1, NULL);
	test_refused_releases(full_semaphore);
	TEST_CHECK("CloseHandle", "closes a thread", CloseHandle(thread) != 0);
	TEST_CHECK("CloseHandle", "closes mutexes and semaphores",
		CloseHandle(g_list_mutex) && CloseHandle(g_count_mutex) && CloseHandle(g_work_semaphore) && CloseHandle(full_semaphore));
	SetLastError(0);
	TEST_CHECK("CloseHandle", "fails on a closed handle", !CloseHandle(g_list_mutex));
	TEST_CHECK("CloseHandle", "fails on NULL (render_device.cpp's unset handles)", !CloseHandle(NULL));
	TEST_CHECK("GetLastError", "is set by a failed call", GetLastError() != 0);
}

/* Check that the last error is read as it was set and that each thread has
   its own. 38 is the number of ERROR_HANDLE_EOF in the game's code
   (port/platform/system_types.h). */
static void test_last_error()
{
	SetLastError(ERROR_HANDLE_EOF);
	TEST_CHECK("SetLastError", "sets what GetLastError reads", GetLastError() == ERROR_HANDLE_EOF);
	TEST_CHECK("GetLastError", "reads what SetLastError set", GetLastError() == 38);
	SetLastError(0);
	TEST_CHECK("SetLastError", "clears it with 0 (files.cpp)", GetLastError() == ERROR_SUCCESS);
	DWORD seen = 0;
	SetLastError(5);
	HANDLE thread = CreateThread(NULL, worker_stack_bytes, error_thread, &seen, 0, NULL);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	TEST_CHECK("GetLastError", "is kept per thread", seen == 0x1234 && GetLastError() == 5);
	TEST_CHECK("SetLastError", "is kept per thread", seen == 0x1234);
}

int main()
{
	test_own_root();
	test_tick_count();
	test_performance_counter();
	test_time_stamp();
	test_calls_that_return();
	test_queue();
	test_last_error();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
