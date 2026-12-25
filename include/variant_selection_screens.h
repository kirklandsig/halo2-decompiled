/* The screen that lists the variants of one game type, saved and built in, and its list. */

#ifndef VARIANT_SELECTION_SCREENS_H
#define VARIANT_SELECTION_SCREENS_H

class c_ui_screen;
struct s_screen_parameters;

/* Creates the screen for editing or creating Slayer variants. */
c_ui_screen *__stdcall variant_slayer_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing a Slayer variant for the lobby. */
c_ui_screen *__stdcall variant_slayer_screen_load_squad(s_screen_parameters *parameters);

/* Creates the Slayer variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_slayer_screen_load_maps(s_screen_parameters *parameters);

/* Creates the screen for editing or creating King of the Hill variants. */
c_ui_screen *__stdcall variant_hill_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing a King of the Hill variant for the lobby. */
c_ui_screen *__stdcall variant_hill_screen_load_squad(s_screen_parameters *parameters);

/* Creates the King of the Hill variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_hill_screen_load_maps(s_screen_parameters *parameters);

/* Creates the screen for editing or creating Oddball variants. */
c_ui_screen *__stdcall variant_oddball_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing an Oddball variant for the lobby. */
c_ui_screen *__stdcall variant_oddball_screen_load_squad(s_screen_parameters *parameters);

/* Creates the Oddball variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_oddball_screen_load_maps(s_screen_parameters *parameters);

/* Creates the screen for editing or creating Juggernaut variants. */
c_ui_screen *__stdcall variant_juggernaut_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing a Juggernaut variant for the lobby. */
c_ui_screen *__stdcall variant_juggernaut_screen_load_squad(s_screen_parameters *parameters);

/* Creates the Juggernaut variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_juggernaut_screen_load_maps(s_screen_parameters *parameters);

/* Creates the screen for editing or creating Capture the Flag variants. */
c_ui_screen *__stdcall variant_ctf_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing a Capture the Flag variant for the lobby. */
c_ui_screen *__stdcall variant_ctf_screen_load_squad(s_screen_parameters *parameters);

/* Creates the Capture the Flag variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_ctf_screen_load_maps(s_screen_parameters *parameters);

/* Creates the screen for editing or creating Assault variants. */
c_ui_screen *__stdcall variant_assault_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing an Assault variant for the lobby. */
c_ui_screen *__stdcall variant_assault_screen_load_squad(s_screen_parameters *parameters);

/* Creates the Assault variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_assault_screen_load_maps(s_screen_parameters *parameters);

/* Creates the screen for editing or creating Territories variants. */
c_ui_screen *__stdcall variant_territories_screen_load_edit(s_screen_parameters *parameters);

/* Creates the screen for choosing a Territories variant for the lobby. */
c_ui_screen *__stdcall variant_territories_screen_load_squad(s_screen_parameters *parameters);

/* Creates the Territories variant list that opens map selection after a choice. */
c_ui_screen *__stdcall variant_territories_screen_load_maps(s_screen_parameters *parameters);

#endif
