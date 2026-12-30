/* Exercise the runtime tests' clock on 64-bit Linux without waiting a real minute.
   clang++ -O1 -fms-extensions port/runtime/linux/test_clock_test.cpp -o build/test_clock_test && build/test_clock_test */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>

static int failures;
#define TEST_CHECK(call, what, condition) ((void)(failures += !(condition)))
static unsigned long GetCurrentThreadId() { return 1; }
#include "../test_clock.h"

/* The host rounds each short sleep to a 16 ms timer tick. Start partway
   through a second so the deadline needs both parts of the clock. */
static long elapsed_ms;
extern "C" int TEST_CLOCK_CALL(__real_)(int clock, test_moment *now)
{
	assert(clock == TEST_CLOCK_STEADY);
	now->seconds = (elapsed_ms + 500) / 1000;
	now->nanoseconds = (elapsed_ms + 500) % 1000 * 1000000;
	return 0;
}

extern "C" int TEST_CLOCK_SLEEP(__real_)(const test_moment *, test_moment *)
{
	elapsed_ms += 16;
	return 0;
}

int main()
{
	const test_moment step = {0, TEST_CLOCK_STEP_MS * 1000000, 0};
	test_clock_take(1);
	const long start = test_clock_now();
	/* A worker asleep past the next step costs no host time. */
	g_test_clock_until[0] = start + 2 * TEST_CLOCK_STEP_MS;
	TEST_CLOCK_SLEEP(__wrap_)(&step, NULL);
	assert(!elapsed_ms && !failures);

	/* The worker wakes but never sleeps again. Fail once after a minute
	   on the host clock and let the owner finish the remaining steps. */
	TEST_CLOCK_SLEEP(__wrap_)(&step, NULL);
	assert(failures == 1 && elapsed_ms == 60000);
	TEST_CLOCK_SLEEP(__wrap_)(&step, NULL);
	assert(failures == 1 && elapsed_ms == 60000);
	assert(test_clock_now() == start + 3 * TEST_CLOCK_STEP_MS);
}
