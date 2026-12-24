// @flags /O1 /Gr
/* The color in which the HUD draws its markers for a local player. */

#include "base_definitions.h"
#include "map_marker_lists.h"

bool new_hud_is_alternate_style(long player_index);

__declspec(noinline) s_color_bits *player_get_marker_color(long player_index);

// Gets the marker color for a local player. Players who see the second HUD style get the second color.
// @retail 0x13927e
s_color_bits *player_get_marker_color(long player_index)
{
	s_color_bits *color = (s_color_bits *)&g_hud_marker_style_colors[0].red;

	if (new_hud_is_alternate_style(player_index))
		color = (s_color_bits *)&g_hud_marker_style_colors[1].red;

	return color;
}
