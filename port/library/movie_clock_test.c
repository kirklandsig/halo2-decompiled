/* Give movie_film_test.c repeatable timing regardless of host load.
   The linker wraps clock_gettime, nanosleep, pthread_create and pthread_join
   so the tests can use the same player object as the game.

   One thread runs at a time. When it sleeps, joins another thread or exits,
   run the thread with the earliest wake time. Advance the clock to that time
   if necessary. Each read of CLOCK_MONOTONIC also advances it by look_ns
   so a loop that polls without sleeping can finish. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "movie_clock_test.h"

int __real_clock_gettime(clockid_t which, struct timespec *now);
int __real_nanosleep(const struct timespec *time, struct timespec *left);
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*start)(void *), void *given);
int __real_pthread_join(pthread_t thread, void **result);
int __wrap_clock_gettime(clockid_t which, struct timespec *now);
int __wrap_nanosleep(const struct timespec *time, struct timespec *left);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*start)(void *), void *given);
int __wrap_pthread_join(pthread_t thread, void **result);

enum { most_threads = 8, look_ns = 10000 };
/* what a thread does; joining: it waits for another's end */
enum place { unused, running, asleep, joining, ended };
static struct {
	enum place place;
	uint64_t wakes;       /* wake time in nanoseconds */
	uint64_t turn;        /* for equal wake times, the first thread queued runs first */
	int joined;           /* joining: the thread it waits for */
	pthread_t thread;
	void *(*start)(void *);
	void *given;
} threads[most_threads] = {{.place = running}}; /* the first is the program's own */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t handed = PTHREAD_COND_INITIALIZER;
static uint64_t now_ns = 1000000000000ull, turns;
static int host_clock;
static __thread int me;

void film_clock_host(void)
{
	host_clock = 1;
}

void film_clock_ahead(unsigned ms)
{
	pthread_mutex_lock(&lock);
	now_ns += ms * 1000000ull;
	pthread_mutex_unlock(&lock);
}

void film_host_sleep(unsigned ms)
{
	struct timespec time = {ms / 1000, (long)(ms % 1000) * 1000000};
	__real_nanosleep(&time, NULL);
}

/* Choose the next thread and wake the waiters. The caller holds the lock
   and has already changed its own state from running. */
static void hand_on(void)
{
	int i, next = -1;
	for (i = 0; i < most_threads; ++i)
		if (threads[i].place == asleep &&
			(next < 0 || threads[i].wakes < threads[next].wakes ||
			(threads[i].wakes == threads[next].wakes && threads[i].turn < threads[next].turn)))
			next = i;
	if (next < 0) {
		fputs("film clock: every thread waits for another\n", stderr);
		abort();
	}
	if (threads[next].wakes > now_ns)
		now_ns = threads[next].wakes;
	threads[next].place = running;
	pthread_cond_broadcast(&handed);
}

/* With the lock held, queue thread i to run at or after until.
   A wake time of now_ns makes it eligible for the next turn. */
static void sleeps(int i, uint64_t until)
{
	threads[i].place = asleep;
	threads[i].wakes = until;
	threads[i].turn = ++turns;
}

/* Under the lock, which is given back while the thread waits. */
static void wait_for_turn(void)
{
	while (threads[me].place != running)
		pthread_cond_wait(&handed, &lock);
}

int __wrap_clock_gettime(clockid_t which, struct timespec *now)
{
	if (host_clock || which != CLOCK_MONOTONIC)
		return __real_clock_gettime(which, now);
	/* no other thread's turn here: the caller may hold a lock that the other wants */
	pthread_mutex_lock(&lock);
	now_ns += look_ns;
	now->tv_sec = (time_t)(now_ns / 1000000000);
	now->tv_nsec = (long)(now_ns % 1000000000);
	pthread_mutex_unlock(&lock);
	return 0;
}

int __wrap_nanosleep(const struct timespec *time, struct timespec *left)
{
	if (host_clock)
		return __real_nanosleep(time, left);
	pthread_mutex_lock(&lock);
	sleeps(me, now_ns + (uint64_t)time->tv_sec * 1000000000 + (uint64_t)time->tv_nsec);
	hand_on();
	wait_for_turn();
	pthread_mutex_unlock(&lock);
	return 0;
}

/* Wait for the new thread's first turn, run its start routine, then
   put any thread waiting to join it back in the queue. */
static void *started(void *given)
{
	void *result;
	int i;
	me = (int)(intptr_t)given;
	pthread_mutex_lock(&lock);
	wait_for_turn();
	pthread_mutex_unlock(&lock);
	result = threads[me].start(threads[me].given);
	pthread_mutex_lock(&lock);
	threads[me].place = ended;
	for (i = 0; i < most_threads; ++i)
		if (threads[i].place == joining && threads[i].joined == me)
			sleeps(i, now_ns);
	hand_on();
	pthread_mutex_unlock(&lock);
	return result;
}

/* Queue the new thread with the current wake time. Its creator keeps
   running until it sleeps, waits for a thread or exits. */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*start)(void *), void *given)
{
	int i, failed;
	if (host_clock)
		return __real_pthread_create(thread, attributes, start, given);
	pthread_mutex_lock(&lock);
	for (i = 0; i < most_threads && threads[i].place != unused; ++i)
		;
	if (i == most_threads) {
		fputs("film clock: more threads than it has room for\n", stderr);
		abort();
	}
	threads[i].start = start;
	threads[i].given = given;
	failed = __real_pthread_create(thread, attributes, started, (void *)(intptr_t)i);
	if (!failed) {
		threads[i].thread = *thread;
		sleeps(i, now_ns);
	}
	pthread_mutex_unlock(&lock);
	return failed;
}

int __wrap_pthread_join(pthread_t thread, void **result)
{
	int i, failed;
	if (host_clock)
		return __real_pthread_join(thread, result);
	pthread_mutex_lock(&lock);
	for (i = 0; i < most_threads; ++i)
		if (threads[i].place != unused && i != 0 && pthread_equal(threads[i].thread, thread))
			break;
	if (i < most_threads && threads[i].place != ended) {
		threads[me].place = joining;
		threads[me].joined = i;
		hand_on();
		wait_for_turn();
	}
	pthread_mutex_unlock(&lock);
	/* The simulated wait is over. Join the host thread before reusing its slot. */
	failed = __real_pthread_join(thread, result);
	pthread_mutex_lock(&lock);
	if (i < most_threads)
		threads[i].place = unused;
	pthread_mutex_unlock(&lock);
	return failed;
}
