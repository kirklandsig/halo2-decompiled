/* port/runtime/test_clock.h: the host's steady clock, as a test moves it on.

   test_clock_take(THREADS) puts the test's thread in charge of the steady
   clock. When that thread calls Sleep with a positive delay, it advances
   the clock in steps of up to 5 milliseconds. Sleep(0) only yields.
   At each step it gives the runtime's THREADS time to finish any work
   due and go back to sleep. This keeps the clock readings independent
   of how busy the PC is. The test waits on the real clock for the threads
   to catch up. If they take too long, it records a failure and stops
   waiting for them. Where threads come and go meanwhile, such as the
   reader that each gamepad gets, g_test_clock_others counts those.

   A test that includes this links with the host's clock and its nanosleep
   wrapped (test.py, CLOCK_WRAPS; windows_tests.py, CLOCK_WRAPS). */
#ifndef PORT_TEST_CLOCK_H
#define PORT_TEST_CLOCK_H

#ifdef PORT_ARM64_32
#define TEST_CLOCK_CALL(prefix) prefix##clock_gettime
#define TEST_CLOCK_SLEEP(prefix) prefix##nanosleep
#elif defined(__ELF__)
#define TEST_CLOCK_CALL(prefix) prefix##__clock_gettime64
#define TEST_CLOCK_SLEEP(prefix) prefix##__nanosleep64
#else
#define TEST_CLOCK_CALL(prefix) prefix##port_host_clock_gettime
#define TEST_CLOCK_SLEEP(prefix) prefix##port_host_nanosleep
#endif

/* The host's timespec, on each of the three kinds of host above. On 64-bit ARM the last word is the upper half of its
   nanoseconds. */
struct test_moment
{
	__int64 seconds;
	long nanoseconds, zero;
};
extern "C" int __cdecl TEST_CLOCK_CALL(__real_)(int clock, test_moment *now);
extern "C" int __cdecl TEST_CLOCK_SLEEP(__real_)(const test_moment *wait, test_moment *left);

enum { TEST_CLOCK_STEADY = 1, TEST_CLOCK_THREADS = 8, TEST_CLOCK_STEP_MS = 5, TEST_CLOCK_MAX_WAIT_MS = 1000000000 };

/* g_test_clock is the test's time in milliseconds since the host time
   saved in g_test_clock_from. It starts at 1. Zero means the host still
   controls the clock.
   The owner advances it. Each sleeping runtime thread claims a free
   slot in g_test_clock_until and stores its wake time there. Zero
   marks a free slot. g_test_clock_threads counts the sleepers the
   owner expects, and g_test_clock_others, if set, returns how many more
   there are now. */
static test_moment g_test_clock_from;
static volatile long g_test_clock, g_test_clock_until[TEST_CLOCK_THREADS];
static unsigned long g_test_clock_owner;
static int g_test_clock_threads, (*g_test_clock_others)();

static long test_clock_now() { return __sync_fetch_and_add(&g_test_clock, 0); }

enum { TEST_CLOCK_REST_NS = 300000, TEST_CLOCK_SETTLE_SECONDS = 60 };

/* Sleep on the host clock while waiting for another thread. */
static void test_clock_rest()
{
	const test_moment rest = {0, TEST_CLOCK_REST_NS, 0};
	TEST_CLOCK_SLEEP(__real_)(&rest, NULL);
}

extern "C" int __cdecl TEST_CLOCK_CALL(__wrap_)(int clock, test_moment *now)
{
	const long gone = clock == TEST_CLOCK_STEADY ? test_clock_now() : 0;
	if (!gone)
		return TEST_CLOCK_CALL(__real_)(clock, now);
	const long nanoseconds = g_test_clock_from.nanoseconds + gone % 1000 * 1000000;
	now->seconds = g_test_clock_from.seconds + gone / 1000 + (nanoseconds >= 1000000000);
	now->nanoseconds = nanoseconds >= 1000000000 ? nanoseconds - 1000000000 : nanoseconds;
	now->zero = 0;
	return 0;
}

/* how many threads sleep until later than now */
static int test_clock_sleepers()
{
	int count = 0;
	for (int i = 0; i < TEST_CLOCK_THREADS; i++)
		count += __sync_fetch_and_add(&g_test_clock_until[i], 0) > test_clock_now();
	return count;
}

static int test_clock_expected()
{
	return g_test_clock_threads + (g_test_clock_others ? g_test_clock_others() : 0);
}

/* whether a thread that is expected to sleep does not, or not past the current test time */
static bool test_clock_awaits()
{
	return test_clock_sleepers() < test_clock_expected();
}

/* Return the host's steady clock reading in nanoseconds. Use elapsed time
   for the timeout because Windows can round each short sleep up to a tick. */
static __int64 test_clock_host_ns()
{
	test_moment now;
	TEST_CLOCK_CALL(__real_)(TEST_CLOCK_STEADY, &now);
	return now.seconds * 1000000000LL + now.nanoseconds;
}

/* Wait for the expected threads to sleep past this step. On timeout,
   record one failure and skip the wait for all subsequent steps. */
static void test_clock_settle()
{
	if (!test_clock_awaits())
		return;
	const __int64 until = test_clock_host_ns() + TEST_CLOCK_SETTLE_SECONDS * 1000000000LL;
	do
	{
		test_clock_rest();
		if (!test_clock_awaits())
			return;
	} while (test_clock_host_ns() < until);
	printf("NOTE  at %ld ms on the test clock %d threads sleep, not %d\n", test_clock_now(), test_clock_sleepers(), test_clock_expected());
	TEST_CHECK("Sleep", "each expected thread reaches its next wait within a minute on the host clock", false);
	g_test_clock_threads = 0;
	g_test_clock_others = NULL;
}

extern "C" int __cdecl TEST_CLOCK_SLEEP(__wrap_)(const test_moment *wait, test_moment *left)
{
	const long now = test_clock_now();
	if (!now)
		return TEST_CLOCK_SLEEP(__real_)(wait, left);
	/* (a whole millisecond at least: a thread that is a rounding error early asks for no time at all, and again) */
	const long asked = wait->seconds >= TEST_CLOCK_MAX_WAIT_MS / 1000 ? TEST_CLOCK_MAX_WAIT_MS :
		(long)wait->seconds * 1000 + (wait->nanoseconds + 999999) / 1000000;
	const long until = now + (asked ? asked : 1);
	if (GetCurrentThreadId() == g_test_clock_owner)
	{
		test_clock_settle();
		while (test_clock_now() < until)
		{
			const long to = until - test_clock_now();
			__sync_fetch_and_add(&g_test_clock, to < TEST_CLOCK_STEP_MS ? to : TEST_CLOCK_STEP_MS);
			test_clock_settle();
		}
		return 0;
	}
	int own = 0;
	while (own < TEST_CLOCK_THREADS && !__sync_bool_compare_and_swap(&g_test_clock_until[own], 0, until))
		own++;
	while (test_clock_now() < until)
		test_clock_rest();
	if (own < TEST_CLOCK_THREADS)
		__sync_lock_release(&g_test_clock_until[own]);
	return 0;
}

/* Give the calling test thread control of the steady clock.
   Call this before the runtime threads that sleep on this clock start.
   Pass the number of those threads that stay for the whole test. Together
   with the threads that g_test_clock_others counts, there may be at most
   TEST_CLOCK_THREADS at a time. */
static void test_clock_take(int threads)
{
	TEST_CLOCK_CALL(__real_)(TEST_CLOCK_STEADY, &g_test_clock_from);
	g_test_clock_owner = GetCurrentThreadId();
	g_test_clock_threads = threads;
	__sync_fetch_and_add(&g_test_clock, 1);
}

#endif
