/* The game checks the local calendar for six holidays. */

#ifndef HOLIDAYS_H
#define HOLIDAYS_H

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

/* Return today's holiday number from the local calendar, or 0 on ordinary days.
   Christmas, New Year's Day, Halloween and July 7 return 1 through 4 and change the seasonal
   object function. July 4 and December 12 return 5 and 6 but leave it at zero. */
long __fastcall holiday_get_today();

#endif
