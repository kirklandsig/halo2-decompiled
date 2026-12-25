/* The HUD's state for each local player and the layouts it draws: opacity and fading, shield and
   ammunition warnings with their sounds, and the conditions and input values that decide what each
   widget shows. */

#ifndef NEW_HUD_STATE_AND_LAYOUTS_H
#define NEW_HUD_STATE_AND_LAYOUTS_H

#include "base_definitions.h"

struct s_player_appearance;
struct s_name_buffer;
struct s_interface_pulse;
struct s_hud_weapon_record;
struct s_hud_player_status;

void __fastcall new_hud_set_opacity(long user_index, real opacity);

/* Gets the opacity of the HUD of a local player, or 1 if the index is not valid. */
real __fastcall new_hud_get_opacity(long user_index);

/* Clears the HUD status last drawn for a local player, which is drawn again while a new one still loads. */
void __fastcall new_hud_clear_drawn_status(long user_index);

/* Describes what the unit aims at (e_hud_target_flags): whether it is a unit that is not hostile, and with a
   full aim the marks of the target on its model and whether a charged weapon can track it. */
void __fastcall new_hud_status_set_target_flags(long object_index, s_hud_player_status *status);

/* Resets the HUD for a new map: fully opaque, with no warning sounds and no shield level shown yet. */
void __fastcall new_hud_initialize_for_new_map(void);

/* Packs the four colors of a player appearance for the HUD shaders and stores the appearance. */
void __fastcall new_hud_set_player_colors(s_player_appearance const *appearance);

/* Selecting NONE clears the player index but keeps the stored appearance and colors. */
void __fastcall new_hud_set_colored_player(long player_index);

/* Reserves the HUD's part of the game state and clears the draw inputs and the statuses last drawn. */
void __fastcall new_hud_allocate_state(void);

/* Reads the local or rival score, variant name or clock from the status being loaded or drawn. A missing
   status or any other character than their e_text_token gives an empty string. */
void __fastcall new_hud_get_score_text(long text_token, s_name_buffer *buffer);

/* Tells whether the HUD is drawn in the current view: it is switched on, no campaign modifier takes it away,
   and the view is first-person, following or the observer's. */
bool __fastcall new_hud_is_shown();

/* Gets which layout fits the viewport (e_hud_layout_size). On a wide screen, a widget at the bottom right uses
   the quarter layout in a half screen too. */
long __fastcall new_hud_get_layout_size(long anchor);

/* Gives the opacity of a warning icon, or the space it takes in the row of icons. Both are 1 until the icon
   fades out. Its opacity drops to 0 in the first half of the fade and its space closes in the second half. */
real __fastcall new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool for_row_scale);

/* When enabled, the icon's space shrinks in the second half of its fade. Otherwise it stays full. */
real __fastcall new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled);

/* The room for a HUD message with its terminator, in UTF-16 code units. */
enum { k_hud_message_text_length = 256 };

/* Copies a localized HUD message into a buffer of k_hud_message_text_length units. */
void __fastcall hud_get_message_text(long string_handle, word *buffer);

/* Copies the first magazine, trigger and lock state into the HUD and returns the layout tag through
   definition_out. */
void __fastcall new_hud_status_set_weapon(long object_index, long *definition_out, s_hud_weapon_record *record);

/* Tells whether everything that the layouts of a HUD status show is loaded, and requests the rest. */
bool __fastcall new_hud_status_is_loaded(long user_index, byte *status_data);

/* Draws all layouts of a HUD status: the weapons, the score display, the unit and its seat. */
void __fastcall new_hud_status_draw(long user_index, byte *status_data);

/* Updates the shared fade and each active HUD, then clears warning flags and stops loops for unused slots. */
void __fastcall new_hud_update(void);

extern s_hud_player_status g_new_hud_drawn_statuses[4];

#endif
