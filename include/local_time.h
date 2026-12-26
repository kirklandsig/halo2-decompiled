/* The game reads the local clock to check for holidays and to give objects the current hour, minute and
   second. */

#ifndef LOCAL_TIME_H
#define LOCAL_TIME_H

struct s_local_time;

/* Reads the local date, hour, minute and second from the console. */
void __fastcall local_time_get(s_local_time *time);

#endif
