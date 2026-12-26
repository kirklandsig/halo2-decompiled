/* The notice before Press Start and the main menu. After sign-in the menu repeats the button press that
   selected Xbox Live. */

#ifndef MAIN_MENU_H
#define MAIN_MENU_H

#include "base_definitions.h"
#include "layout_checks.h"

/* After sign-in the menu repeats the Xbox Live button press. The first three fields match s_widget_event. */
struct s_main_menu_selection
{
	long type;
	long controller_index;
	long param;  /* Button number, as in s_widget_event. */
	short source;  /* 0xff for a full press. */
};
CHECK_SIZE(s_main_menu_selection, 0x10);

class c_ui_screen;
struct s_screen_parameters;

/* The window manager shows this notice once before Press Start when online play is required. */
c_ui_screen *__stdcall legalese_open(s_screen_parameters *parameters);

/* Queues the new menu in the requested window and returns the screen. */
c_ui_screen *__stdcall main_menu_open(s_screen_parameters *parameters);

#endif
