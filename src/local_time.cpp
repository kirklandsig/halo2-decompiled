// @flags /O2 /Gr
/* LOCAL_TIME.CPP */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>

struct s_local_time
{
	long year;
	long month;
	long day;
	long hour;
	long minute;
	long second;
};

// Gets the local year, month, day, hour, minute and second.
// @retail 0x139030
void local_time_get(s_local_time *time)
{
	SYSTEMTIME st;

	memset(time, 0, sizeof(s_local_time));
	GetLocalTime(&st);
	time->year = st.wYear;
	time->month = st.wMonth;
	time->day = st.wDay;
	time->hour = st.wHour;
	time->minute = st.wMinute;
	time->second = st.wSecond;
}