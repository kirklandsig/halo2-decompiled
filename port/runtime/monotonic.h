/* Provides a steady clock for the runtime, graphics and sound outputs,
   and the host's wall clock for file timestamps. The wall clock keeps
   running when the app pauses the game's clocks.
   The steady clock gives time in the units each caller uses. It multiplies
   whole seconds and divides the fraction of a second separately so a
   32-bit host can divide in 32 bits. */
#ifndef PORT_MONOTONIC_H
#define PORT_MONOTONIC_H

#include <stdint.h>
#ifdef _WIN32
#include "host_windows.h"
#else
#include <time.h>
#endif

static inline struct timespec port_monotonic_time(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return now;
}

/* File timestamps follow the host clock. */
#ifdef PORT_APP
struct timespec port_wall_time(void);
#else
static inline struct timespec port_wall_time(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return now;
}
#endif

static inline uint64_t port_monotonic_ns(void)
{
	struct timespec now = port_monotonic_time();
	return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
}

static inline uint64_t port_monotonic_us(void)
{
	struct timespec now = port_monotonic_time();
	return (uint64_t)now.tv_sec * 1000000u + (unsigned long)(now.tv_nsec / 1000);
}

static inline int64_t port_monotonic_ms(void)
{
	struct timespec now = port_monotonic_time();
	return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* Returns the microseconds since *BEFORE, but MOST at the most, and sets *BEFORE to now.
   If the PC sleeps between calls, at most MOST microseconds count toward the wait for that interval. */
static inline uint64_t port_monotonic_spent_us(uint64_t *before, uint64_t most)
{
	const uint64_t now = port_monotonic_us(), spent = now - *before;
	*before = now;
	return spent < most ? spent : most;
}

/* the deadline for a wait of that many milliseconds: on the calendar's clock a
   wait would last an hour longer when that is set an hour back meanwhile */
static inline struct timespec port_monotonic_deadline(uint32_t milliseconds)
{
	struct timespec until = port_monotonic_time();
	until.tv_sec += milliseconds / 1000;
	until.tv_nsec += (long)(milliseconds % 1000) * 1000000L;
	if (until.tv_nsec >= 1000000000L)
	{
		until.tv_sec++;
		until.tv_nsec -= 1000000000L;
	}
	return until;
}

#endif
