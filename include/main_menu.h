/* The legal notice that can come before Press Start, and the main menu that opens after sign-in.
   A choice of Xbox Live waits until a user is signed in online. The menu then repeats it for the
   controller that made it. A lost connection cancels the wait. */

#ifndef MAIN_MENU_H
#define MAIN_MENU_H

#include "base_definitions.h"

class c_ui_screen;
struct s_screen_parameters;

/* Queues the notice and returns its screen. The window manager selects it once before Press Start
   when online play is required and no player is signed in. */
c_ui_screen *__stdcall legalese_open(s_screen_parameters *parameters);

/* Queues the new menu in the requested window and returns the screen. */
c_ui_screen *__stdcall main_menu_open(s_screen_parameters *parameters);

#endif
