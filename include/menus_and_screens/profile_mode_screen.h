/* The profile picker for local or online sign-in shows four rows at a time.
   Its class is c_profile_mode_screen in profile_select_screen.h.
   Both loaders assume allocation succeeds. If no window accepts the request, the screen is freed
   and the returned pointer is invalid. */

#ifndef PROFILE_MODE_SCREEN_H
#define PROFILE_MODE_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queues the picker for local sign-in in the requested window and returns the screen. */
c_ui_screen *__stdcall profile_mode_screen_load(s_screen_parameters *parameters);

/* Queues and returns the picker that also asks for an online account when needed. */
c_ui_screen *__stdcall profile_mode_screen_load_online(s_screen_parameters *parameters);

#endif
