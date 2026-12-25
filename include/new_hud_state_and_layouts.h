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

void __fastcall new_hud_set_opacity(long user_index, real value);

/* Gets the opacity of the HUD of a local player, or 1 if the index is not valid. */
real __fastcall new_hud_get_opacity(long user_index);

/* Clears the HUD status last drawn for a local player, which is drawn again while a new one still loads. */
void __fastcall new_hud_clear_drawn_status(long index);

/* Bit 1 marks a nonhostile unit. At an aim value of at least 1, marker bits 4 and 8 set 0x10 and 4
   respectively. At that same threshold, bit 8 marks a trackable target if either weapon with a HUD
   layout is charging. */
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
   status or unknown string handle gives an empty string. */
void __fastcall new_hud_get_score_text(long string_handle, s_name_buffer *buffer);

/* Tells whether the HUD is drawn in the current view: it is switched on, campaign modifier 6 is not
   active, and the view is first-person, following or the observer's. */
bool __fastcall new_hud_is_shown();

/* Gets which layout fits the viewport: 0 for full, 1 for half and 2 for quarter screen. The mode is the
   anchor of a widget: on a wide screen, anchor 3 (bottom right) uses the quarter layout in a half
   screen too. */
long __fastcall new_hud_get_layout_size(long mode);

/* With no fade timer both values are 1. During the 0.66-second fade, opacity (for_row_scale false) drops from 1
   to 0 in the first half. The space in the row (for_row_scale true) closes in the second half.
   Multiplying the seconds left by 1.5151515 gives the fraction of the 0.66-second fade remaining. */
real __fastcall new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool for_row_scale);

/* When enabled, the icon's space shrinks in the second half of its fade. Otherwise it stays full. */
real __fastcall new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled);

/* Copies a localized HUD message into a buffer of 256 UTF-16 code units. */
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
