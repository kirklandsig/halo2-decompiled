/* The joining screen shows the connection stage until the simulation can start.
   In multiplayer it fades the sound out on entry and back in on exit. */

#ifndef SESSION_JOINING_SCREEN_H
#define SESSION_JOINING_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Sets clears_history in the supplied parameters so Back cannot reopen the previous menu.
   Queues the screen in the requested window and returns it. */
c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters);

#endif
