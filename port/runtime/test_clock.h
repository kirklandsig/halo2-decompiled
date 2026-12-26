/* port/runtime/test_clock.h: the host's steady clock, as a test moves it on.

   test_clock_take(THREADS) stops the clock. From then on the test's own
   Sleep moves it, by as long as it says and in no time of the PC's, and
   returns when each of the runtime's THREADS that sleep has done what was
   due and sleeps again. So the runtime sees the same moments however busy
   the PC is. A test that includes this links with the host's clock and its
   nanosleep wrapped (test.py, CLOCK_WRAPS; windows_tests.py, CLOCK_WRAPS). */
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

/* the host's timespec, on each of them. On 64-bit ARM the last word is the upper half of its nanoseconds */
struct test_moment
{
	__int64 seconds;
	long nanoseconds, zero;
};
extern "C" int __cdecl TEST_CLOCK_CALL(__real_)(int clock, test_moment *now);
extern "C" int __cdecl TEST_CLOCK_SLEEP(__real_)(const test_moment *wait, test_moment *left);

enum { TEST_CLOCK_STEADY = 1, TEST_CLOCK_THREADS = 4, TEST_CLOCK_STEP = 5, TEST_CLOCK_FOR_EVER = 1000000000 };

/* When the test took the clock, and the milliseconds since then: 0 while it is the host's. The test's thread; the
   runtime's threads that sleep by the clock, and until when each does (0 while it is awake) */
static test_moment g_test_clock_from;
static volatile long g_test_clock, g_test_clock_until[TEST_CLOCK_THREADS];
static unsigned long g_test_clock_owner;
static int g_test_clock_threads;

static long test_clock_now() { return __sync_fetch_and_add(&g_test_clock, 0); }

/* a moment of the PC's own, for a thread that waits for the clock */
static void test_clock_rest()
{
	const test_moment rest = {0, 300000, 0};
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

/* until all the threads sleep. One that does not in a minute of the PC's is waited for no more */
static void test_clock_settle()
{
	for (int i = 0; i < 200000 && test_clock_sleepers() < g_test_clock_threads; i++)
		test_clock_rest();
	if (test_clock_sleepers() < g_test_clock_threads)
	{
		TEST_CHECK("Sleep", "each of the runtime's threads comes to its next wait", false);
		g_test_clock_threads = 0;
	}
}

extern "C" int __cdecl TEST_CLOCK_SLEEP(__wrap_)(const test_moment *wait, test_moment *left)
{
	const long now = test_clock_now();
	if (!now)
		return TEST_CLOCK_SLEEP(__real_)(wait, left);
	/* (a whole millisecond at least: a thread that is a rounding error early asks for no time at all, and again) */
	const long asked = wait->seconds >= 1000000 ? TEST_CLOCK_FOR_EVER :
		(long)wait->seconds * 1000 + (wait->nanoseconds + 999999) / 1000000;
	const long until = now + (asked ? asked : 1);
	if (GetCurrentThreadId() == g_test_clock_owner)
	{
		test_clock_settle();
		while (test_clock_now() < until)
		{
			const long to = until - test_clock_now();
			__sync_fetch_and_add(&g_test_clock, to < TEST_CLOCK_STEP ? to : TEST_CLOCK_STEP);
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

/* Called by the test's thread, before the runtime's THREADS that sleep by the clock start */
static void test_clock_take(int threads)
{
	TEST_CLOCK_CALL(__real_)(TEST_CLOCK_STEADY, &g_test_clock_from);
	g_test_clock_owner = GetCurrentThreadId();
	g_test_clock_threads = threads;
	__sync_fetch_and_add(&g_test_clock, 1);
}

#endif
