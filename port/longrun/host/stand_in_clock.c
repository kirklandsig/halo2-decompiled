/* port/longrun/host/stand_in_clock.c: puts a program's steady clock forward, as a PC's sleep does on a system whose clock
   goes on in it (Windows). Loaded ahead of the C library (LD_PRELOAD), it adds the seconds that the file named by
   STAND_IN_CLOCK holds. A wait until a time by that clock is taken back by as much, so that it ends when it would have.
   The date is left alone. starts/stand_ins.py builds it for the 32-bit game and for Wine's server as a 64-bit library. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* the C library's calls whose times have 64 bits: a 32-bit library has names of their own for them */
#ifdef __LP64__
#define NAME_READ "clock_gettime"
#define NAME_SLEEP "clock_nanosleep"
#define NAME_WAIT "pthread_cond_timedwait"
#define NAME_CLOCKWAIT "pthread_cond_clockwait"
#define NAME_CLOCKLOCK "pthread_mutex_clocklock"
#else
#define NAME_READ "__clock_gettime64"
#define NAME_SLEEP "__clock_nanosleep_time64"
#define NAME_WAIT "__pthread_cond_timedwait64"
#define NAME_CLOCKWAIT "__pthread_cond_clockwait64"
#define NAME_CLOCKLOCK "__pthread_mutex_clocklock64"
#endif

/* a time of 32 bits, as a program built without -D_TIME_BITS=64 asks for it */
struct old_time
{
	int seconds, nanoseconds;
};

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
int mutex_clocklock_64(pthread_mutex_t *mutex, clockid_t clock, const struct timespec *time)
	__asm__(NAME_CLOCKLOCK);

/* the C library's own */
static int (*own_read)(clockid_t, struct timespec *);
static int (*own_sleep)(clockid_t, int, const struct timespec *, struct timespec *);
static int (*own_wait)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
static int (*own_clockwait)(pthread_cond_t *, pthread_mutex_t *, clockid_t, const struct timespec *);
static int (*own_clocklock)(pthread_mutex_t *, clockid_t, const struct timespec *);

/* Find the C library's clock and wait functions.
   The wrappers also call this directly if they run before the constructor. */
__attribute__((constructor)) static void start(void)
{
	*(void **)&own_read = dlsym(RTLD_NEXT, NAME_READ);
	*(void **)&own_sleep = dlsym(RTLD_NEXT, NAME_SLEEP);
	*(void **)&own_wait = dlsym(RTLD_NEXT, NAME_WAIT);
	*(void **)&own_clockwait = dlsym(RTLD_NEXT, NAME_CLOCKWAIT);
	*(void **)&own_clocklock = dlsym(RTLD_NEXT, NAME_CLOCKLOCK);
}

/* ---- how far the clock is put forward ---- */

#define LOOKS 20 /* parts of a second: the file is read again when the clock has come to another part */
static int ahead;     /* seconds */
static int looked_at; /* when the file was read last, counted in looks */

static int steady(clockid_t clock)
{
	return clock == CLOCK_MONOTONIC || clock == CLOCK_MONOTONIC_RAW || clock == CLOCK_MONOTONIC_COARSE ||
		clock == CLOCK_BOOTTIME;
}

static void look(const struct timespec *time)
{
	const int now = (int)(time->tv_sec * LOOKS + time->tv_nsec / (1000000000 / LOOKS));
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
	time->nanoseconds = (int)whole.tv_nsec;
	return result;
}
#endif

/* ---- the waits until a time ---- */

/* Convert a deadline on the advanced steady clock back to the host's clock.
   All three pthread wrappers use this estimate, even the two with a clock
   argument. Only pthread_cond_timedwait lacks one. Treat a deadline at least
   a year beyond the advanced steady clock as a calendar date and leave it unchanged. */
static struct timespec taken_back(const struct timespec *time)
{
	const int seconds = __atomic_load_n(&ahead, __ATOMIC_ACQUIRE);
	const int year = 86400 * 365;
	struct timespec own = *time, now;
	own_read(CLOCK_MONOTONIC, &now);
	if (time->tv_sec < now.tv_sec + seconds + year)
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

int mutex_clocklock_64(pthread_mutex_t *mutex, clockid_t clock, const struct timespec *time)
{
	struct timespec own;
	if (!own_clocklock)
		start();
	own = taken_back(time);
	return own_clocklock(mutex, clock, &own);
}
