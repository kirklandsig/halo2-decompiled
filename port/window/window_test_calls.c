/* port/window/window_test_calls.c: for the window's Linux test program
   only (window_test.cpp; test.py builds it in and links the program with
   the linker's wrapping of two host calls, the clock and the lock). Each
   call of the host's clock or of its lock-taking, from any of the
   program's objects, is counted on the calling thread before it goes on to
   the host's own; window_test_calls gives the calling thread's counts. So
   a check can tell, without timing anything, that a call of the window's
   did no such work: port_window_answer with no window open (round 346,
   lane 4's round 365) reads neither. */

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
