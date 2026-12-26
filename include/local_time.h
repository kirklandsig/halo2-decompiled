/* The game reads the local clock to check for holidays and to give objects the current hour, minute and
   second. */

#ifndef LOCAL_TIME_H
#define LOCAL_TIME_H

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

/* Fills the six longs of s_local_time with the console's local year, month, day, hour, minute and second. */
void __fastcall local_time_get(s_local_time *time);

#endif
