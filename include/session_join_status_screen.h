/* Screen 0xcc blocks input while the local players join a network session. */

#ifndef SESSION_JOIN_STATUS_SCREEN_H
#define SESSION_JOIN_STATUS_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

c_ui_screen *__stdcall session_join_status_screen_load(s_screen_parameters *parameters);
void __fastcall session_join_status_screen_open();

#endif
