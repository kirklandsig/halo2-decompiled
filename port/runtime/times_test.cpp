/* port/runtime/times_test.cpp: tests of the system time, local time and
   file time calls through the game's declarations: 100-nanosecond units
   (start_prompt_screen.cpp), CompareFileTime's negative/0/1 results (cache_file_slots.cpp,
   window_channels.cpp), the date fields local_time_get reads, and the
   conversions profile_and_variant_screens.cpp makes to show a message's time. */

#include "test.h"
#include "test_root.h"

static const unsigned __int64 units_per_millisecond = 10000;
static const unsigned __int64 units_per_second = 1000 * units_per_millisecond;

static unsigned __int64 value_of(const FILETIME &time)
{
	return ((unsigned __int64)time.dwHighDateTime << 32) | time.dwLowDateTime;
}

static FILETIME file_time(unsigned __int64 value)
{
	FILETIME time;
	time.dwLowDateTime = (DWORD)value;
	time.dwHighDateTime = (DWORD)(value >> 32);
	return time;
}

/* the system time moves forward in 100 ns units */
static void system_time()
{
	FILETIME first, second;
	GetSystemTimeAsFileTime(&first);
	Sleep(100);
	GetSystemTimeAsFileTime(&second);
	unsigned __int64 elapsed = value_of(second) - value_of(first);
	TEST_CHECK("GetSystemTimeAsFileTime", "counts 100 ns units (100 ms sleep)",
		elapsed >= 99 * units_per_millisecond && elapsed < 2 * units_per_second);
	TEST_CHECK("GetSystemTimeAsFileTime", "fills both halves", first.dwHighDateTime != 0);
	TEST_CHECK("CompareFileTime", "orders the system time", CompareFileTime(&second, &first) == 1);
}

static void compares()
{
	/* One tick separates b from a across the low word's rollover. */
	FILETIME a = file_time(0x0000000100000000ULL),
		b = file_time(0x00000000ffffffffULL),
		c = file_time(0x0000000100000000ULL);
	TEST_CHECK("CompareFileTime", "later is exactly 1 (window_channels.cpp)", CompareFileTime(&a, &b) == 1);
	TEST_CHECK("CompareFileTime", "earlier is below 0", CompareFileTime(&b, &a) < 0);
	TEST_CHECK("CompareFileTime", "equal is 0", CompareFileTime(&a, &c) == 0);
}

/* a known date: 2000-01-01 00:00:01.234 UTC, in the port's count from 1601 */
static void known_date()
{
	const unsigned __int64 seconds_1601_to_1970 = 11644473600ULL;
	const unsigned __int64 seconds_1970_to_2000 = 946684800ULL;
	FILETIME known = file_time((seconds_1601_to_1970 + seconds_1970_to_2000) * units_per_second + 1234 * units_per_millisecond);
	SYSTEMTIME parts;
	test_fill(&parts, 0xff, sizeof(parts));
	TEST_CHECK("FileTimeToSystemTime", "succeeds", FileTimeToSystemTime(&known, &parts) != 0);
	TEST_CHECK("FileTimeToSystemTime", "gives year, month, day, hour, minute, second",
		parts.wYear == 2000 && parts.wMonth == 1 && parts.wDay == 1 &&
		parts.wHour == 0 && parts.wMinute == 0 && parts.wSecond == 1);

	/* Advance from January 1 to leap day, then add 13 hours, 7 minutes and 9 seconds. */
	FILETIME later = file_time(value_of(known) +
		(((31 + 28) * 24 + 13) * 3600 + 7 * 60 + 9) * units_per_second);
	FileTimeToSystemTime(&later, &parts);
	TEST_CHECK("FileTimeToSystemTime", "counts months from 1 (2000-02-29 13:07:10)",
		parts.wYear == 2000 && parts.wMonth == 2 && parts.wDay == 29 &&
		parts.wHour == 13 && parts.wMinute == 7 && parts.wSecond == 10);
}

/* Checks that GetLocalTime agrees with the system time converted by
   FileTimeToLocalFileTime and FileTimeToSystemTime. Also checks that the
   conversion moves the time by whole quarter hours, at most 14 hours. */
static void local_time()
{
	SYSTEMTIME local, converted, universal;
	FILETIME now, local_now;
	GetLocalTime(&local);
	GetSystemTimeAsFileTime(&now);
	TEST_CHECK("GetLocalTime", "gives a date in range",
		local.wYear >= 2025 && local.wMonth >= 1 && local.wMonth <= 12 && local.wDay >= 1 && local.wDay <= 31 &&
		local.wHour < 24 && local.wMinute < 60 && local.wSecond < 61);
	TEST_CHECK("FileTimeToLocalFileTime", "succeeds", FileTimeToLocalFileTime(&now, &local_now) != 0);

	/* Check the offset in 100 ns units and the quarter hours in calendar
	   fields. This avoids 64-bit division helpers that some test builds omit. */
	__int64 offset = (__int64)(value_of(local_now) - value_of(now));
	const __int64 max_offset = 14 * 3600 * units_per_second;
	FileTimeToSystemTime(&now, &universal);
	FileTimeToSystemTime(&local_now, &converted);
	long minute_remainder = ((long)converted.wMinute - (long)universal.wMinute + 60) % 15;
	TEST_CHECK("FileTimeToLocalFileTime", "moves by a whole quarter hour, at most 14 hours",
		minute_remainder == 0 && converted.wSecond == universal.wSecond &&
		offset <= max_offset && offset >= -max_offset);
	long minutes_local = ((long)local.wDay * 24 + local.wHour) * 60 + local.wMinute;
	long minutes_converted = ((long)converted.wDay * 24 + converted.wHour) * 60 + converted.wMinute;
	TEST_CHECK("GetLocalTime", "agrees with the converted system time",
		local.wYear == converted.wYear && local.wMonth == converted.wMonth &&
		minutes_converted - minutes_local >= 0 && minutes_converted - minutes_local <= 1);
}

#ifndef __ELF__
/* Stands in for the runtime's call that turns a time into a local date.
   In the Windows build the linker's /WRAP (windows_tests.py) sends the
   runtime's calls of port_host_localtime_r to the __wrap_ function here.
   While g_out_of_range is true it returns NULL, as for a date the host
   cannot give. Otherwise it passes the call on to the real function. */
static bool g_out_of_range;
extern "C" void *__cdecl __real_port_host_localtime_r(const __int64 *when, void *parts);
extern "C" void *__cdecl __wrap_port_host_localtime_r(const __int64 *when, void *parts)
{
	return g_out_of_range ? NULL : __real_port_host_localtime_r(when, parts);
}

static void outside_calendar()
{
	SYSTEMTIME time;
	test_fill(&time, 0xff, sizeof(time));
	g_out_of_range = true;
	GetLocalTime(&time);
	g_out_of_range = false;
	TEST_CHECK("GetLocalTime", "an unrepresentable date is left empty", !time.wYear && !time.wMonth && !time.wDay);
}
#endif

int main()
{
	test_own_root();
	system_time();
	compares();
	known_date();
	local_time();
#ifndef __ELF__
	outside_calendar();
#endif
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
