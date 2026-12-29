/* The joining screen shows the connection stage until the simulation can start.
   In multiplayer it fades the sound out on entry and back in on exit. */

#ifndef SESSION_JOINING_SCREEN_H
#define SESSION_JOINING_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queues the joining screen in the requested window and returns it.
   Sets clears_history in the supplied parameters so Back cannot reopen the previous menu. */
c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters);

#endif
