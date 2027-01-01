/* Check the host tests on 64-bit Linux when a thread cannot start.
   The host layer needs x86_64 for its x87 checks.
   clang -std=c99 -O1 -fms-extensions -fshort-wchar -Wno-ignored-attributes -Iport/platform -Iport/runtime/windows \
       -ffunction-sections -fdata-sections -Wl,--gc-sections port/runtime/windows/thread_failure_test.c \
       -o build/thread_failure_test && build/thread_failure_test
*/
#define _WIN32
#include "../host_windows_calls.h"

/* Run successful starts immediately with distinct IDs. A failed start leaves
   an invalid ID so even an attempted join is visible to this test. */
static unsigned long current = 1;
static unsigned attempts, fail_at, pending, bad_joins;

static int simulate_start(pthread_t *thread, void *(*routine)(void *), void *argument)
{
	*thread = ++attempts;
	if (attempts == fail_at)
		return 1;
	pending |= 1u << attempts;
	current = attempts + 1;
	routine(argument);
	current = 1;
	return 0;
}

static int join(pthread_t thread)
{
	unsigned bit = 1u << thread;
	if (!(pending & bit))
		bad_joins++;
	pending &= ~bit;
	return 0;
}

/* Store the fake time in *now, advance it by 100 ms and return 0.
   One step passes the 60 ms deadline in wait_deadline and stays
   below the half-second limit in test_thread_ids. */
static int tick(struct timespec *now)
{
	enum { STEP_MS = 100 };
	static int elapsed_ms;
	now->tv_sec = elapsed_ms / 1000;
	now->tv_nsec = elapsed_ms % 1000 * 1000000L;
	elapsed_ms += STEP_MS;
	return 0;
}

#define pthread_create(thread, attr, routine, arg) simulate_start(thread, routine, arg)
#define pthread_join(thread, result) join(thread)
#define pthread_mutex_lock(mutex) 0
#define pthread_mutex_unlock(mutex) 0
#define pthread_mutex_clocklock(mutex, clock, deadline) 0
#define pthread_cond_clockwait(cond, mutex, clock, deadline) ETIMEDOUT
#undef clock_gettime
#define clock_gettime(clock, now) tick(now)
#define port_host_thread_id_source() 1
#define port_host_thread_id() current
#define port_host_message(text, seconds) ((void)0)
#define GetProcAddress(library, name) NULL
#define fflush(file) 0
#define access _access
#define printf(...) ((void)0)
#define main host_test_main
#include "host_layer_test.c"
#undef main

unsigned long __stdcall GetThreadId(void *thread) { return current; }
void *__stdcall GetCurrentThread(void) { return NULL; }
void *__stdcall LoadLibraryA(const char *name) { return NULL; }

int main(void)
{
	fail_at = 1;
	test_steady_waits();
	if (test_failures != 1 || bad_joins || pending)
		return 1;
	attempts = test_failures = 0;
	fail_at = 4;
	test_thread_ids();
	if (test_failures != 1 || attempts != 8 || bad_joins || pending)
		return 2;
	attempts = test_failures = 0;
	fail_at = 1;
	if (!test_message() || !test_failures || bad_joins || pending)
		return 3;
	return 0;
}
