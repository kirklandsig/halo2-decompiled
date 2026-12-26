/* The "press start" screen that comes before the main menu. */

#ifndef START_PROMPT_SCREEN_H
#define START_PROMPT_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Set clears_history in parameters, queue the new screen in the requested window and return it. */
c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters);

#endif
