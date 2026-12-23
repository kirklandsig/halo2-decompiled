/* port/longrun/host/stand_in_clock.c: loaded ahead of the C library of a
   32-bit program, puts the steady clock forward by the seconds that a file
   named by STAND_IN_CLOCK holds, read anew twenty times a second: what a
   program finds after a PC slept whose clock went on, as that of Windows
   does. The threads' waits until a time by that clock are taken back by as
   much, so that they end when they would have. The date is left alone.
   Built with 64 bits for a time, as the port's own files are; the calls
   have the C library's names for that. A second build, for a 64-bit
   program (Wine's server), has the names there. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

struct old_time
{
	int seconds, parts;
};

#ifdef __LP64__
#define NAME_READ "clock_gettime"
#define NAME_SLEEP "clock_nanosleep"
#define NAME_WAIT "pthread_cond_timedwait"
#define NAME_CLOCKWAIT "pthread_cond_clockwait"
#else
#define NAME_READ "__clock_gettime64"
#define NAME_SLEEP "__clock_nanosleep_time64"
#define NAME_WAIT "__pthread_cond_timedwait64"
#define NAME_CLOCKWAIT "__pthread_cond_clockwait64"
#endif

int clock_gettime_64(clockid_t clock, struct timespec *time) __asm__(NAME_READ);
#ifndef __LP64__
int clock_gettime_32(clockid_t clock, struct old_time *time) __asm__("clock_gettime");
#endif
int clock_nanosleep_64(clockid_t clock, int flags, const struct timespec *time, struct timespec *left)
	__asm__(NAME_SLEEP);
int cond_timedwait_64(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *time)
	__asm__(NAME_WAIT);
int cond_clockwait_64(pthread_cond_t *condition, pthread_mutex_t *mutex, clockid_t clock, const struct timespec *time)
	__asm__(NAME_CLOCKWAIT);

static int (*own_read)(clockid_t, struct timespec *);
static int (*own_sleep)(clockid_t, int, const struct timespec *, struct timespec *);
static int (*own_wait)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
static int (*own_clockwait)(pthread_cond_t *, pthread_mutex_t *, clockid_t, const struct timespec *);
static int ahead;     /* seconds */
static int looked_at; /* twentieths of a second */

__attribute__((constructor)) static void start(void)
{
	*(void **)&own_read = dlsym(RTLD_NEXT, NAME_READ);
	*(void **)&own_sleep = dlsym(RTLD_NEXT, NAME_SLEEP);
	*(void **)&own_wait = dlsym(RTLD_NEXT, NAME_WAIT);
	*(void **)&own_clockwait = dlsym(RTLD_NEXT, NAME_CLOCKWAIT);
}

static int steady(clockid_t clock)
{
	return clock == CLOCK_MONOTONIC || clock == CLOCK_MONOTONIC_RAW || clock == CLOCK_MONOTONIC_COARSE ||
		clock == CLOCK_BOOTTIME;
}

static void look(const struct timespec *time)
{
	const int now = (int)(time->tv_sec * 20 + time->tv_nsec / 50000000);
	const char *name = getenv("STAND_IN_CLOCK");
	FILE *file;
	int seconds;
	if (!name || now == __atomic_exchange_n(&looked_at, now, __ATOMIC_ACQ_REL))
		return;
	file = fopen(name, "r");
	if (file && fscanf(file, "%d", &seconds) == 1)
		__atomic_store_n(&ahead, seconds, __ATOMIC_RELEASE);
	if (file)
		fclose(file);
}

int clock_gettime_64(clockid_t clock, struct timespec *time)
{
	int result;
	if (!own_read)
		start();
	result = own_read(clock, time);
	if (result == 0 && steady(clock))
	{
		look(time);
		time->tv_sec += __atomic_load_n(&ahead, __ATOMIC_ACQUIRE);
	}
	return result;
}

#ifndef __LP64__
int clock_gettime_32(clockid_t clock, struct old_time *time)
{
	struct timespec whole;
	int result = clock_gettime_64(clock, &whole);
	time->seconds = (int)whole.tv_sec;
	time->parts = (int)whole.tv_nsec;
	return result;
}
#endif

/* a time by the clock put forward, as the host has it; one by the date,
   which is decades past the steady clock's, stays */
static struct timespec taken_back(const struct timespec *time)
{
	const int seconds = __atomic_load_n(&ahead, __ATOMIC_ACQUIRE);
	struct timespec own = *time, now;
	own_read(CLOCK_MONOTONIC, &now);
	if (time->tv_sec < now.tv_sec + seconds + 86400 * 365)
		own.tv_sec -= seconds;
	return own;
}

int clock_nanosleep_64(clockid_t clock, int flags, const struct timespec *time, struct timespec *left)
{
	struct timespec own = *time;
	if (!own_sleep)
		start();
	if ((flags & TIMER_ABSTIME) && steady(clock))
		own = taken_back(time);
	return own_sleep(clock, flags, &own, left);
}

int cond_timedwait_64(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *time)
{
	struct timespec own;
	if (!own_wait)
		start();
	own = taken_back(time);
	return own_wait(condition, mutex, &own);
}

int cond_clockwait_64(pthread_cond_t *condition, pthread_mutex_t *mutex, clockid_t clock, const struct timespec *time)
{
	struct timespec own;
	if (!own_clockwait)
		start();
	own = taken_back(time);
	return own_clockwait(condition, mutex, clock, &own);
}
