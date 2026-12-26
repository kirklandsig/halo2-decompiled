// @flags /O2 /Gr
/* The game checks the local calendar for six holidays. Object functions use the holiday number
   to select a seasonal value in holiday_get_function_value. */

#include "holidays.h"
#include "local_time.h"

enum
{
	_month_january = 1,
	_month_july = 7,
	_month_october = 10,
	_month_december = 12
};

// Return today's holiday number from the local calendar, or zero on ordinary days.
// Only the first four holidays change the object function value.
// @retail 0x139090
long holiday_get_today()
{
	long holiday = _holiday_none;
	s_local_time time;

	local_time_get(&time);
	if (time.month == _month_december && time.day == 25)
	{
		holiday = _holiday_christmas;
	}
	else if (time.month == _month_january && time.day == 1)
	{
		holiday = _holiday_new_years_day;
	}
	else if (time.month == _month_october && time.day == 31)
	{
		holiday = _holiday_halloween;
	}
	else if (time.month == _month_july && time.day == 7)
	{
		holiday = _holiday_july_7;
	}
	else if (time.month == _month_july && time.day == 4)
	{
		holiday = _holiday_independence_day;
	}
	else if (time.month == _month_december && time.day == 12)
	{
		holiday = _holiday_december_12;
	}
	return holiday;
}
