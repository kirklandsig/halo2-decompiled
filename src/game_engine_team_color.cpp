// @flags /O2 /Gr
/* The color of a team in a multiplayer game. */

#include "base_definitions.h"
#include "player_team_colors.h"
#include "game_engine_team_color.h"

// Uses pink if the multiplayer globals tag index is NONE or the team falls outside its color table.
// @retail 0x15fe20
void game_engine_get_team_color(long team_index, color3f *color)
{
	*color = team_get_color(team_index);
}
