/* The screen that shows the progress of a task, such as saving a game. */

#ifndef PROGRESS_SCREEN_H
#define PROGRESS_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *parameters);

#endif
