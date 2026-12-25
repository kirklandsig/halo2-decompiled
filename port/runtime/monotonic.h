/* Elapsed time for the runtime and sound outputs. Convert the fractional
   second separately so a 32-bit host can use a 32-bit division. */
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

/* File timestamps and the flusher's deadlines follow the host clock. */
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

static inline int64_t port_monotonic_ms(void)
{
	struct timespec now = port_monotonic_time();
	return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

#endif
