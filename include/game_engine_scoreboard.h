/* The multiplayer scoreboard, and two tests that hide a player's HUD (the display over the view): whether the
   scoreboard is fully open and whether the view is still black. Also looks up the texts of multiplayer games. */

#ifndef GAME_ENGINE_SCOREBOARD_H
#define GAME_ENGINE_SCOREBOARD_H

#include "base_definitions.h"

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

/* Tells whether a player's HUD may be drawn. It stays visible until the scoreboard finishes opening, a quarter of a
   second after it starts. */
bool __fastcall game_engine_can_draw_hud(long player_index);

/* Copies a multiplayer string into a buffer of 256 wide characters. A missing string gives empty text.
   Without the tag, its string list or a loaded language table, the buffer stays as it is. */
void __fastcall game_engine_get_localized_text(long string_handle, word *buffer);

/* Returns true while a local user's view stays black because the level's geometry is still loading.
   game_engine_render_overlay releases it when the geometry arrives or after more draws of this view
   than there are ticks in three seconds. */
bool __fastcall game_engine_is_blackout_held(long user_index);

/* Builds the board at the requested opacity, draws icons and row backgrounds, then connection bars and text.
   The local player's row gets a border. */
void __fastcall game_engine_scoreboard_draw(long player_index, real alpha);

#endif
