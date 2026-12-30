/* port/runtime/times.c: the system time as a file time, the local time,
   file time compares and conversions.

   What the callers rely on:
   - a file time counts 100-nanosecond units: start_prompt_screen.cpp
     compares a difference of two with a number of seconds times 10000000;
   - CompareFileTime returns exactly 1 when the first is later
     (window_channels.cpp tests == 1), 0 when equal (font_loading.cpp,
     cache_file_reads.cpp) and less than 0 when earlier (cache_file_slots.cpp
     tests > 0 and <= 0);
   - GetLocalTime fills year +0, month +2, day +6, hour +8, minute +0xa and
     second +0xc (local_time_get);
   - FileTimeToLocalFileTime and FileTimeToSystemTime turn a message's time
     into a date to show (profile_and_variant_screens.cpp).
   The count starts at 1601-01-01 UTC (the port's choice). The game also
   counts six-minute intervals from that date (recent_players_cache.cpp).
   Months count from 1 (January) and days from 1. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <string.h>
#include <time.h>
#endif

#include "runtime.h"

/* seconds from 1601-01-01 to 1970-01-01 */
#define PORT_UNIX_EPOCH_SECONDS 11644473600LL
#define PORT_UNITS_PER_SECOND 10000000LL

/* Convert Unix seconds and nanoseconds to a count of 100 ns intervals
   since 1601-01-01 UTC. Discard fractions of an interval because the
   game compares stored file times for exact equality (font_loading.cpp). */
uint64_t port_file_time_from_unix(int64_t seconds, long nanoseconds)
{
	return (uint64_t)((seconds + PORT_UNIX_EPOCH_SECONDS) * PORT_UNITS_PER_SECOND + nanoseconds / 100);
}

/* Return whole seconds since 1970, negative for earlier dates. */
static int64_t port_file_time_to_unix_seconds(uint64_t value)
{
	return (int64_t)(value / PORT_UNITS_PER_SECOND) - PORT_UNIX_EPOCH_SECONDS;
}

uint64_t port_file_time_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return port_file_time_from_unix(now.tv_sec, now.tv_nsec);
}

void port_file_time_store(FILETIME *time, uint64_t value)
{
	time->dwLowDateTime = (DWORD)value;
	time->dwHighDateTime = (DWORD)(value >> 32);
}

static uint64_t port_file_time_load(const FILETIME *time)
{
	return ((uint64_t)time->dwHighDateTime << 32) | time->dwLowDateTime;
}

static void port_system_time_store(SYSTEMTIME *system_time, const struct tm *parts, long milliseconds)
{
	memset(system_time, 0, sizeof(*system_time));
	system_time->wYear = (WORD)(parts->tm_year + 1900);
	system_time->wMonth = (WORD)(parts->tm_mon + 1);
	system_time->wDay = (WORD)parts->tm_mday;
	system_time->wHour = (WORD)parts->tm_hour;
	system_time->wMinute = (WORD)parts->tm_min;
	system_time->wSecond = (WORD)parts->tm_sec;
	/* the two words the game never reads keep the weekday (+4) and the
	   milliseconds (+0xe) (the port's choice) */
	system_time->wDayOfWeek = (WORD)parts->tm_wday;
	system_time->wMilliseconds = (WORD)milliseconds;
}

PORT_EXPORT(GetSystemTimeAsFileTime, "_GetSystemTimeAsFileTime@4");
void WINAPI port_GetSystemTimeAsFileTime(FILETIME *time)
{
	port_file_time_store(time, port_file_time_now());
}

PORT_EXPORT(GetLocalTime, "_GetLocalTime@4");
void WINAPI port_GetLocalTime(SYSTEMTIME *time)
{
	struct timespec now;
	struct tm parts;
	clock_gettime(CLOCK_REALTIME, &now);
	if (localtime_r(&now.tv_sec, &parts))
		port_system_time_store(time, &parts, now.tv_nsec / 1000000L);
	else
		memset(time, 0, sizeof(*time));
}

PORT_EXPORT(CompareFileTime, "_CompareFileTime@8");
LONG WINAPI port_CompareFileTime(const FILETIME *first, const FILETIME *second)
{
	uint64_t a = port_file_time_load(first);
	uint64_t b = port_file_time_load(second);
	return a > b ? 1 : a < b ? -1 : 0;
}

/* Returns the seconds to add to UTC to get the host's local time at the
   given time, which counts in seconds since 1970. Returns 0 if the host
   cannot convert that time. FileTimeToLocalFileTime then succeeds and
   leaves the time unchanged. */
#ifdef _WIN32
static long port_local_offset(int64_t seconds) { return port_host_local_offset(seconds); }
#else
static long port_local_offset(int64_t seconds)
{
	struct tm parts;
	time_t when = (time_t)seconds;
	return localtime_r(&when, &parts) ? parts.tm_gmtoff : 0;
}
#endif

PORT_EXPORT(FileTimeToLocalFileTime, "_FileTimeToLocalFileTime@8");
BOOL WINAPI port_FileTimeToLocalFileTime(const FILETIME *time, FILETIME *local_time)
{
	uint64_t value = port_file_time_load(time);
	int64_t seconds = port_file_time_to_unix_seconds(value);
	port_file_time_store(local_time,
		value + (uint64_t)((int64_t)port_local_offset(seconds) * PORT_UNITS_PER_SECOND));
	return TRUE;
}

/* Break the count into calendar fields without applying a time zone offset.
   For a local date the caller has already applied it with FileTimeToLocalFileTime. */
PORT_EXPORT(FileTimeToSystemTime, "_FileTimeToSystemTime@8");
BOOL WINAPI port_FileTimeToSystemTime(const FILETIME *time, SYSTEMTIME *system_time)
{
	uint64_t value = port_file_time_load(time);
	time_t seconds = (time_t)port_file_time_to_unix_seconds(value);
	struct tm parts;
	if (!gmtime_r(&seconds, &parts))
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	port_system_time_store(system_time, &parts, (long)(value % PORT_UNITS_PER_SECOND / 10000));
	return TRUE;
}
