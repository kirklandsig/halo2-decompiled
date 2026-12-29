/* Each loader queues a list of saved and built-in variants in the requested window and returns the screen.
   Edit allows creation and editing. Squad tries to set the lobby variant and closes the screen even if
   the lobby rejects the choice. Maps opens map selection after a choice. */

#ifndef VARIANT_SELECTION_SCREENS_H
#define VARIANT_SELECTION_SCREENS_H

class c_ui_screen;
struct s_screen_parameters;

/* Slayer */
c_ui_screen *__stdcall variant_slayer_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_slayer_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_slayer_screen_load_maps(s_screen_parameters *parameters);

/* King of the Hill */
c_ui_screen *__stdcall variant_hill_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_maps(s_screen_parameters *parameters);

/* Oddball */
c_ui_screen *__stdcall variant_oddball_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_maps(s_screen_parameters *parameters);

/* Juggernaut */
c_ui_screen *__stdcall variant_juggernaut_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_maps(s_screen_parameters *parameters);

/* Capture the Flag */
c_ui_screen *__stdcall variant_ctf_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_maps(s_screen_parameters *parameters);

/* Assault */
c_ui_screen *__stdcall variant_assault_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_maps(s_screen_parameters *parameters);

/* Territories */
c_ui_screen *__stdcall variant_territories_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_maps(s_screen_parameters *parameters);

#endif
