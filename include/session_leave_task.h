/* This task screen appears when the whole local machine leaves the squad. session_lobby_begin_leave asks
   to leave the party and match before opening the screen. */

#ifndef SESSION_LEAVE_TASK_H
#define SESSION_LEAVE_TASK_H

class c_online_task_screen;

/* The task finishes immediately if networking is off or the session manager is in state zero. */
void __stdcall session_leave_task_screen_begin(c_online_task_screen *screen);

#endif
