// @flags /O1 /Gr
/* The color in which the HUD draws its markers for a local player. */

#include "base_definitions.h"
#include "map_marker_lists.h"
#include "new_hud_player_style.h"

// Returns the marker color for the local player's HUD style. The HUD uses only the RGB words, starting at red.
// @retail 0x13927e
s_color_bits *player_get_marker_color(long local_player_index)
{
	s_color_bits *color = (s_color_bits *)&g_hud_marker_style_colors[_hud_marker_style_default].red;

	if (new_hud_is_alternate_style(local_player_index))
		color = (s_color_bits *)&g_hud_marker_style_colors[_hud_marker_style_alternate].red;

	return color;
}
