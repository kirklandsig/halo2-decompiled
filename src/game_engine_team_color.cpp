// @flags /O2 /Gr
#include "base_definitions.h"
#include "player_team_colors.h"

// Copies the team color or its default into the supplied RGB value.
// @retail 0x15fe20
void game_engine_get_team_color(long team_index, color3f *color)
{
	*color = team_get_color(team_index);
}
