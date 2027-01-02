/* Draws the multiplayer scoreboard and looks up multiplayer text. One test tells whether the scoreboard
   lets the game draw the player's HUD (the display over the view). Another tests the wait flag
   for geometry. */

#ifndef GAME_ENGINE_SCOREBOARD_H
#define GAME_ENGINE_SCOREBOARD_H

#include "base_definitions.h"

/* String handle for the heading of the score column. */
enum { k_scoreboard_score_label = 0x8000102 };

/* Column widths in pixels. Player rows reserve room for an icon between place and name. */
enum
{
	k_place_column_width = 0x19,
	k_player_icon_width = 0x14,
	k_player_name_offset = k_place_column_width + k_player_icon_width,
	k_rounds_column_width = 0x32,
	k_score_column_width = 0x36,
	k_connection_column_width = 7
};

/* Tells whether the scoreboard allows the player's HUD to draw. It blocks the HUD once its opening
   ticks span a quarter second. */
bool __fastcall game_engine_can_draw_hud(long player_index);

/* Copies a multiplayer string into a buffer of 256 wide characters. A missing string gives empty text.
   Without the tag, its string list or a loaded language table, the buffer stays as it is. */
void __fastcall game_engine_get_localized_text(long string_handle, word *buffer);

/* Tests this view's geometry wait flag. Fade opacity is separate.
   game_engine_render_overlay clears the flag when no geometry is missing or after more draws
   with missing geometry than there are ticks in three seconds. */
bool __fastcall game_engine_is_blackout_held(long user_index);

/* Builds and draws the scoreboard. As alpha rises from 0 to 1, the rows fade in from top to bottom.
   Icons come first, followed by row backgrounds and connection bars, then text. The local player's row
   gets a border. */
void __fastcall game_engine_scoreboard_draw(long player_index, real alpha);

#endif
