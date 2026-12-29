/* The colors of a player's unit and, in Territories, of the flag at each territory the player holds. */

#ifndef GAME_ENGINE_PLAYER_COLORS_H
#define GAME_ENGINE_PLAYER_COLORS_H

struct s_player_appearance;
struct color3f;

/* Always fills four colors and returns whether the unit should use them. In a team game a valid
   team puts its color first and the player's first color second. With team_index NONE the first
   two colors are white. Outside a match the appearance decides whether to apply the colors. */
bool __fastcall game_engine_get_player_colors(
	s_player_appearance const *appearance, short team_index, color3f *colors);

#endif
