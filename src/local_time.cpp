// @flags /O2 /Gr
/* The game reads the local clock to check for holidays and to give objects
   the current hour, minute and second. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "local_time.h"

struct s_local_time
{
	long year;
	long month;
	long day;
	long hour;
	long minute;
	long second;
};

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