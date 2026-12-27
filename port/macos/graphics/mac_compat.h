/* port/macos/graphics/mac_compat.h: the Linux calls that the drawing code and
   the window make and macOS does not have, for the tests of build.py, which
   put it in front of each C file (-include). The game's own build has
   port/macos/host/compat.h in its place, never both. Only the plain tests
   leave the game's addresses where they are. */
#ifndef PORT_MACOS_GRAPHICS_COMPAT_H
#define PORT_MACOS_GRAPHICS_COMPAT_H

#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
#endif

/* Store the difference between UNTIL and the current time on CLOCK in LEFT.
   Return true if the deadline is still ahead. */
static inline int port_mac_left(clockid_t clock, const struct timespec *until, struct timespec *left)
{
	struct timespec now;
	clock_gettime(clock, &now);
	left->tv_sec = until->tv_sec - now.tv_sec;
	left->tv_nsec = until->tv_nsec - now.tv_nsec;
	if (left->tv_nsec < 0)
	{
		left->tv_sec--;
		left->tv_nsec += 1000000000;
	}
	return left->tv_sec >= 0 && (left->tv_sec > 0 || left->tv_nsec > 0);
}

/* Sleep for the given duration, or until the deadline on CLOCK if TIMER_ABSTIME is set.
   Return zero on success or the error number on failure, as Linux does. */
static inline int clock_nanosleep(clockid_t clock, int flags, const struct timespec *until, struct timespec *rest)
{
	struct timespec left = *until;
	if (flags & TIMER_ABSTIME && !port_mac_left(clock, until, &left))
		return 0;
	return nanosleep(&left, rest) ? errno : 0;
}

static inline int pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex, clockid_t clock,
	const struct timespec *until)
{
	struct timespec left;
	if (!port_mac_left(clock, until, &left))
		return ETIMEDOUT;
	return pthread_cond_timedwait_relative_np(cond, mutex, &left);
}

/* Try to lock the mutex and return the result of the first attempt that does not report it busy.
   macOS has no timed lock here, so wait 50 microseconds between attempts.
   Return ETIMEDOUT if the mutex is busy and the deadline has passed. */
static inline int pthread_mutex_clocklock(pthread_mutex_t *mutex, clockid_t clock, const struct timespec *until)
{
	struct timespec left, nap = { 0, 50000 };
	int result;
	while ((result = pthread_mutex_trylock(mutex)) == EBUSY)
	{
		if (!port_mac_left(clock, until, &left))
			return ETIMEDOUT;
		nanosleep(&nap, NULL);
	}
	return result;
}

/* Return ENOSYS because this host has no clock ID for another thread's processor time.
   In graphics_threads.c, port_pipe_worker_cpu_ns then reports zero to the code that
   adjusts the number of drawing threads. */
static inline int pthread_getcpuclockid(pthread_t thread, clockid_t *clock)
{
	(void)thread;
	(void)clock;
	return ENOSYS;
}

/* glibc's: hand freed memory back to the system; nothing to do here */
static inline int malloc_trim(size_t keep)
{
	(void)keep;
	return 0;
}

#ifndef st_mtim
#define st_mtim st_mtimespec
#endif

/* no reservation of disk room here (ENOSYS): the file grows as it is written */
static inline int fallocate(int descriptor, int mode, off_t offset, off_t length)
{
	(void)descriptor, (void)mode, (void)offset, (void)length;
	errno = ENOSYS;
	return -1;
}

#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER

/* The backend asks for "libvulkan.so.1". MoltenVK is opened itself by
   default: Homebrew's loader hides it from a program that does not ask for
   portability drivers (graphics_vulkan.c does not). HALO2_PORT_MACOS_VULKAN
   names another library. */
static inline void *port_mac_dlopen(const char *name, int how)
{
	if (name && strcmp(name, "libvulkan.so.1") == 0)
	{
		const char *other = getenv("HALO2_PORT_MACOS_VULKAN");
		name = other && *other ? other : "/opt/homebrew/lib/libMoltenVK.dylib";
	}
	return dlopen(name, how);
}
#define dlopen(name, how) port_mac_dlopen(name, how)

#endif
