// @flags /O2 /Gr
/* The game checks the local calendar for six holidays. Object functions use the holiday number
   to select a seasonal value in holiday_get_function_value. */

#include "base_definitions.h"
#include "holidays.h"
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

enum
{
	_holiday_none = 0,
	_holiday_christmas,
	_holiday_new_years_day,
	_holiday_halloween,
	_holiday_july_7,
	_holiday_independence_day,
	_holiday_december_12
};

// The result is zero on ordinary days. Only the first four holidays change the object function value.
// @retail 0x139090
long holiday_get_today()
{
	long holiday = _holiday_none;
	s_local_time time;

	local_time_get(&time);
	if (time.month == 12 && time.day == 25)
	{
		holiday = _holiday_christmas;
	}
	else if (time.month == 1 && time.day == 1)
	{
		holiday = _holiday_new_years_day;
	}
	else if (time.month == 10 && time.day == 31)
	{
		holiday = _holiday_halloween;
	}
	else if (time.month == 7 && time.day == 7)
	{
		holiday = _holiday_july_7;
	}
	else if (time.month == 7 && time.day == 4)
	{
		holiday = _holiday_independence_day;
	}
	else if (time.month == 12 && time.day == 12)
	{
		holiday = _holiday_december_12;
	}
	return holiday;
}
