/* The game checks the local calendar for six holidays. */

#ifndef HOLIDAYS_H
#define HOLIDAYS_H

/* Return 0 on ordinary days. Christmas, New Year's Day, Halloween and July 7 return 1 through 4
   and change the seasonal object function. July 4 and December 12 return 5 and 6 but leave it at zero. */
long __fastcall holiday_get_today();

#endif
