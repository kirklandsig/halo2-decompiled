// @flags /O2 /Gr
/* The color of a team in a multiplayer game. */

#include "base_definitions.h"
#include "player_team_colors.h"

// Gets the color of a team from the multiplayer globals, or the default color for an index without a team.
// @retail 0x15fe20
void game_engine_get_team_color(long team_index, color3f *color)
{
	*color = team_get_color(team_index);
}
