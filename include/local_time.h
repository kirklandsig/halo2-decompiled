/* The game reads the local clock to check for holidays and to give objects the current hour, minute and
   second. */

#ifndef LOCAL_TIME_H
#define LOCAL_TIME_H

struct s_local_time;

/* Fills the six longs of s_local_time with the console's local year, month, day, hour, minute and second. */
void __fastcall local_time_get(s_local_time *time);

#endif
