/* port/window/window_test_calls.c counts each thread's calls to clock_gettime and
   pthread_mutex_lock for the Linux window tests in window_test.cpp. test.py tells
   the linker to route both calls here from every object in the program. Each wrapper
   counts the call and passes it on to the host. Without measuring elapsed time,
   the test can check that port_window_answer makes neither call when no window is open. */

#define _GNU_SOURCE
#include <pthread.h>
#include <time.h>

static __thread unsigned long window_test_clock_reads, window_test_lock_takings;

int __real_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now);
int __real_pthread_mutex_lock(pthread_mutex_t *lock);
int __wrap_pthread_mutex_lock(pthread_mutex_t *lock);
void window_test_calls(unsigned long *clock_reads, unsigned long *lock_takings);

int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	window_test_clock_reads++;
	return __real_clock_gettime(clock, now);
}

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
