/* The squad settings screen of the lobby: a list of what the leader of the squad can change, with the
   name, a description and a picture of the entry in focus. */

#ifndef SQUAD_SETTINGS_SCREEN_H
#define SQUAD_SETTINGS_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Creates the squad settings screen and hands it to its window. */
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters);

#endif
