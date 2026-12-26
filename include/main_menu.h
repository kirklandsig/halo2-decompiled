/* The notice before Press Start and the main menu. After sign-in the menu repeats the A button press
   that selected Xbox Live. */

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
