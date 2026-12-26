/* The lobby's squad settings screen shows the leader's options and previews the highlighted choice. */

#ifndef SQUAD_SETTINGS_SCREEN_H
#define SQUAD_SETTINGS_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queue the new screen in the requested window and return it. */
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters);

#endif
