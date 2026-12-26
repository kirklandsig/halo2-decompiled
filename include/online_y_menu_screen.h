/* Open the Xbox Live friends, clan and recent players tabs from the Y button. */

#ifndef ONLINE_Y_MENU_SCREEN_H
#define ONLINE_Y_MENU_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queue the menu in the requested window and return it, or NULL if allocation fails. */
c_ui_screen *__stdcall online_y_menu_open(s_screen_parameters *parameters);

#endif
