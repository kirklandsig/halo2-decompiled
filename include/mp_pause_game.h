/* The multiplayer pause menu opens in the window of the player who presses Start.
   It offers Change Teams in a custom game if the variant allows switching and either
   enables teams or lets players play without a team. */

#ifndef MP_PAUSE_GAME_H
#define MP_PAUSE_GAME_H

#include "base_definitions.h"

class c_ui_screen;
struct s_screen_parameters;

/* Create the screen for the requested users, queue it in their window and return it.
   If no window fits the request, the window manager frees the screen and the returned pointer is no longer valid. */
c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters);

#endif
