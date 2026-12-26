/* The wait screen covers the return to the main menu while this machine leaves the squad. */

#ifndef SESSION_LEAVE_TASK_H
#define SESSION_LEAVE_TASK_H

class c_online_task_screen;

/* Each update sets the leaving message and finishes the task if networking has stopped
   or the session manager has returned to the state without a session. */
void __stdcall session_leave_task_screen_update(c_online_task_screen *screen);

#endif
