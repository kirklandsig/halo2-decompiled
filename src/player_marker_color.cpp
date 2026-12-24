#include "base_definitions.h"
#include "map_marker_lists.h"

// @flags /O1 /Gr

/* PLAYER_MARKER_COLOR.CPP: the color of a player's markers, the second marker
   color when 0x22acb4 holds for the player */

/* not decompiled yet (src/stubs/lane_h.cpp) */
bool new_hud_is_alternate_style(long player_index);

__declspec(noinline) s_color_bits *player_get_marker_color(long player_index);

// Gets the color of the HUD markers of a local player, one of two by the kind of character played.
// @retail 0x13927e
s_color_bits *player_get_marker_color(long player_index)
{
	s_color_bits *color = (s_color_bits *)&g_hud_marker_style_colors[0].red;

	if (new_hud_is_alternate_style(player_index))
		color = (s_color_bits *)&g_hud_marker_style_colors[1].red;

	return color;
}
