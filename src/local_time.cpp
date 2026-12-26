// @flags /O2 /Gr
/* The game reads the local clock to check for holidays and to give objects
   the current hour, minute and second. */

#include <xtl.h>
#include <string.h>
#include "local_time.h"
#include "layout_checks.h"

struct s_local_time
{
	long year;
	long month;
	long day;
	long hour;
	long minute;
	long second;
};
CHECK_SIZE(s_local_time, 0x18);

// @retail 0x139030
void local_time_get(s_local_time *time)
{
	SYSTEMTIME system_time;

	memset(time, 0, sizeof(s_local_time));
	GetLocalTime(&system_time);
	time->year = system_time.wYear;
	time->month = system_time.wMonth;
	time->day = system_time.wDay;
	time->hour = system_time.wHour;
	time->minute = system_time.wMinute;
	time->second = system_time.wSecond;
}
