/* port/window/window_test_calls.c counts each thread's calls to clock_gettime and
   pthread_mutex_lock for the Linux window tests in window_test.cpp. test.py tells
   the linker to route both calls here from every object in the program. Each wrapper
   counts the call. The steady clock can run on test time. Without measuring elapsed time,
   the test can check that port_window_answer makes neither call when no window is open. */

#define _GNU_SOURCE
#include <pthread.h>
#include <time.h>
#include "window_test_clock.h"

static __thread unsigned long window_test_clock_reads, window_test_lock_takings;

int __real_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now);
int __real_pthread_mutex_lock(pthread_mutex_t *lock);
int __wrap_pthread_mutex_lock(pthread_mutex_t *lock);
void window_test_calls(unsigned long *clock_reads, unsigned long *lock_takings);

/* One steady clock for the window and the runtime. The presenting
   thread advances it. Other threads, including the script's, can read
   it. During cost measurements add the gaps between frames to the
   running clock so the work itself still takes real time. */
static unsigned elapsed_us;
static int stopped;
static struct timespec began;

void window_test_clock_freeze(void)
{
	__real_clock_gettime(CLOCK_MONOTONIC, &began);
	__atomic_store_n(&stopped, 1, __ATOMIC_RELEASE);
}

void window_test_advance(unsigned microseconds)
{
	__atomic_add_fetch(&elapsed_us, microseconds, __ATOMIC_RELEASE);
}

static int test_time(clockid_t clock, struct timespec *now)
{
	if (clock != CLOCK_MONOTONIC)
		return 0;
	if (__atomic_load_n(&stopped, __ATOMIC_ACQUIRE))
		*now = began;
	else if (!__atomic_load_n(&elapsed_us, __ATOMIC_RELAXED) || __real_clock_gettime(clock, now))
		return 0;
	unsigned elapsed = __atomic_load_n(&elapsed_us, __ATOMIC_RELAXED);
	now->tv_nsec += (long)(elapsed % 1000000) * 1000;
	now->tv_sec += elapsed / 1000000 + now->tv_nsec / 1000000000;
	now->tv_nsec %= 1000000000;
	return 1;
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	window_test_clock_reads++;
	if (test_time(clock, now))
		return 0;
	return __real_clock_gettime(clock, now);
}

/* On 32-bit Linux the runtime builds with 64-bit times. Its gamepad
   script also runs due steps synchronously before each game read. */
#if __SIZEOF_LONG__ == 4
struct runtime_time
{
	long long seconds;
	long nanoseconds, padding;
};
int __real___clock_gettime64(clockid_t clock, struct runtime_time *now);
int __wrap___clock_gettime64(clockid_t clock, struct runtime_time *now);
int __wrap___clock_gettime64(clockid_t clock, struct runtime_time *now)
{
	struct timespec at;
	window_test_clock_reads++;
	if (!test_time(clock, &at))
		return __real___clock_gettime64(clock, now);
	now->seconds = at.tv_sec;
	now->nanoseconds = at.tv_nsec;
	now->padding = 0;
	return 0;
}
#endif

int __wrap_pthread_mutex_lock(pthread_mutex_t *lock)
{
	window_test_lock_takings++;
	return __real_pthread_mutex_lock(lock);
}

/* the calling thread's counts so far */
void window_test_calls(unsigned long *clock_reads, unsigned long *lock_takings)
{
	*clock_reads = window_test_clock_reads;
	*lock_takings = window_test_lock_takings;
}
