/* The join status screen blocks input while local players join a session.
   Failures and cancellations show a dialog to signed-in players. Success is silent.
   The screen closes when the session manager leaves the joining state. */

#ifndef SESSION_JOIN_STATUS_SCREEN_H
#define SESSION_JOIN_STATUS_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queues the screen in the requested window and returns it. */
c_ui_screen *__stdcall session_join_status_screen_load(s_screen_parameters *parameters);

/* Opens the status screen in the shared submenu window. */
void __fastcall session_join_status_screen_open();

#endif
