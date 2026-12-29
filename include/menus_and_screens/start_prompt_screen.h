/* The "press start" screen that comes before the main menu. */

#ifndef START_PROMPT_SCREEN_H
#define START_PROMPT_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Creates the press start screen, queues it in the requested window and returns it.
   Sets clears_history in parameters so the window clears its screen history. */
c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters);

#endif
