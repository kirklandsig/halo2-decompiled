/* The game checks the local calendar for six holidays. */

#ifndef HOLIDAYS_H
#define HOLIDAYS_H

/* The result is zero on ordinary days. Only the first four holidays change the object function value. */
long __fastcall holiday_get_today();

#endif
