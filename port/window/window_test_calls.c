/* port/window/window_test_calls.c: counts how often a thread reads the host's clock
   and takes a lock, for the window's Linux test program (window_test.cpp). test.py has
   the linker lead both calls here, from every object of the program, and they go on to
   the host's own. So a check can tell without timing anything that a call of the
   window's costs nothing: port_window_answer with no window open does neither. */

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
