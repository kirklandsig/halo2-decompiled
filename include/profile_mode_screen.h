/* The screen on which a controller signs in with one of the saved profiles, four of which show at a time. */

#ifndef PROFILE_MODE_SCREEN_H
#define PROFILE_MODE_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Opens the screen for local sign-in. */
c_ui_screen *__stdcall profile_mode_screen_load(s_screen_parameters *parameters);

/* Opens the screen for online sign-in. */
c_ui_screen *__stdcall profile_mode_screen_load_online(s_screen_parameters *parameters);

#endif
