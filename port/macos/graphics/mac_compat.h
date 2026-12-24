/* port/macos/graphics/mac_compat.h: put in front of the port's C files on
   macOS (-include). The Linux calls they make that macOS does not have. No
   address translation is done here. Comes after port/macos/host/compat.h
   where both are used: what that gives is left to it. */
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

/* what is left until a time on CLOCK; 0 when it has passed */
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

/* returns the error number, as Linux's does */
static inline int clock_nanosleep(clockid_t clock, int flags, const struct timespec *until, struct timespec *rest)
{
	struct timespec left = *until;
	if (flags & TIMER_ABSTIME && !port_mac_left(clock, until, &left))
		return 0;
	return nanosleep(&left, rest) ? errno : 0;
}

#ifndef pthread_cond_clockwait
static inline int pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex, clockid_t clock,
	const struct timespec *until)
{
	struct timespec left;
	if (!port_mac_left(clock, until, &left))
		return ETIMEDOUT;
	return pthread_cond_timedwait_relative_np(cond, mutex, &left);
}
#endif

/* macOS has no timed lock: tried every 50 microseconds */
#ifndef pthread_mutex_clocklock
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
#endif

/* another thread's processor time has no clockid here: the software path's
   "follow" rule then reads 0, as on a host with no such clock */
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

#ifndef fallocate
static inline int fallocate(int descriptor, int mode, off_t offset, off_t length)
{
	(void)descriptor, (void)mode, (void)offset, (void)length;
	errno = ENOSYS;
	return -1;
}
#endif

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
