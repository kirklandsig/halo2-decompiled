/* The state of each local player's HUD and the layouts it draws. A layout is a tag that lists the widgets for
   a weapon, the score, the unit or its seat. The HUD tracks shield and ammunition warnings. While a new status
   waits for images or text, the HUD draws the last status that passed the loading checks.
   Start at new_hud_update for the state, or at new_hud_status_is_loaded and new_hud_status_draw for the layouts. */

#ifndef NEW_HUD_STATE_AND_LAYOUTS_H
#define NEW_HUD_STATE_AND_LAYOUTS_H

#include "base_definitions.h"
#include "hud_status.h"

/* Space for a message and its terminator, in UTF-16 code units. */
enum { k_hud_message_text_length = 256 };

// The first warning flash can be shorter or longer to line up with another icon.
// Later flashes last half a second.
#define k_warning_icon_flash_seconds 0.5f

struct s_name_buffer;

/* Last HUD status that passed the loading checks for each local player.
   A widget that changes fonts can still need characters when drawn. */
extern s_hud_player_status g_new_hud_drawn_statuses[k_hud_user_count];

/* Sets the opacity of the HUD of a local player, from 0 for transparent to 1 for opaque. Stores the value
   as supplied. Ignores invalid user indices. */
void __fastcall new_hud_set_opacity(long user_index, real opacity);

/* Gets the opacity of the HUD of a local player, or 1 if the index is not valid. */
real __fastcall new_hud_get_opacity(long user_index);

/* Clears the saved status for a local player and sets every layout index to NONE. This leaves
   no saved layouts to draw while the next HUD loads. */
void __fastcall new_hud_clear_drawn_status(long user_index);

/* Rebuilds target_flags for the object the unit aims at. Pass the aiming unit's index in unit_index.
   One flag identifies a non-hostile unit. At full aim the HUD copies two flags from the selected
   target on the object's model. It also records whether a charged weapon with a HUD layout can
   track the target. */
void __fastcall new_hud_status_set_target_flags(long unit_index, s_hud_player_status *status);

/* Resets the HUD for a new map: fully opaque, with no warning sounds and no shield level shown yet. */
void __fastcall new_hud_initialize_for_new_map(void);

/* Packs the four colors of a player appearance for the HUD shaders and stores the appearance. */
void __fastcall new_hud_set_player_colors(s_player_appearance const *appearance);

/* Selects the player whose appearance supplies the HUD shader colors. NONE clears the player index but
   keeps the stored appearance and colors. */
void __fastcall new_hud_set_colored_player(long player_index);

/* Reserves the HUD's part of the game state and clears the draw inputs and the statuses last drawn. */
void __fastcall new_hud_allocate_state(void);

/* Copies the local score, rival score, variant name or clock selected by an e_text_token.
   An unknown token or no current status gives an empty string. */
void __fastcall new_hud_get_score_text(long text_token, s_name_buffer *buffer);

/* Tests whether the current view allows the HUD. It must be switched on, the no-HUD campaign
   modifier must be off and the view must be first-person, following or the spectator's.
   The game mode can still suppress the player's HUD when the scoreboard is open. */
bool __fastcall new_hud_is_shown();

/* Gets which layout fits the viewport (e_hud_layout_size) for a widget with this anchor (e_hud_anchor).
   On a wide screen, a widget at the bottom right uses the quarter layout in a half screen too. */
long __fastcall new_hud_get_layout_size(long anchor);

/* Gives the opacity of a warning icon or, with for_row_scale, the space it takes in the row of icons, as the
   part of a full icon. Both are 1 until the icon fades out. Its opacity drops to 0 in the first half of the
   fade and its space closes in the second half. */
real __fastcall new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool for_row_scale);

/* Gives the space that a warning icon takes in the row of icons, as the part of a full icon. When enabled,
   it shrinks in the second half of the icon's fade. Otherwise it stays 1. */
real __fastcall new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled);

/* Copies a localized message to a buffer of k_hud_message_text_length units.
   A missing HUD string list, unloaded language table or missing string handle gives an empty string. */
void __fastcall hud_get_message_text(long string_handle, word *buffer);

/* Fills the weapon record from the first magazine, battery, heat, trigger, barrel and target lock.
   Writes the weapon's HUD layout tag index or NONE to layout_index_out. */
void __fastcall new_hud_status_set_weapon(long weapon_index, long *layout_index_out, s_hud_weapon_record *record);

/* Makes this s_hud_player_status current and returns true if no visible widget has a pending request.
   The checks request images and characters in the font already set for drawing.
   A widget that selects a different font can still need characters when drawn.
   The stowed weapon is checked both before and after the other weapons. */
bool __fastcall new_hud_status_is_loaded(long user_index, byte *status_data);

/* Makes this s_hud_player_status current and draws its weapon, score, unit and seat layouts.
   The stowed weapon draws both before and after the other weapons. */
void __fastcall new_hud_status_draw(long user_index, byte *status_data);

/* Advances the shared fade and each active HUD by one tick. For slots without a player, clears stored
   warning sound indices, asks loops to stop and lets other sounds finish on their own. */
void __fastcall new_hud_update(void);

#endif
