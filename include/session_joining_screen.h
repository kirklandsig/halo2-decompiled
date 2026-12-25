/* Screen 0xe7 shows the connection stage while the network simulation waits to start. */

#ifndef SESSION_JOINING_SCREEN_H
#define SESSION_JOINING_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Bit 2 clears the window's screen history so Back cannot return to the previous menu. */
c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters);

#endif
