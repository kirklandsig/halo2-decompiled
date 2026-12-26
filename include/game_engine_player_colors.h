/* The colors that a player's unit has in a multiplayer match. */

#ifndef GAME_ENGINE_PLAYER_COLORS_H
#define GAME_ENGINE_PLAYER_COLORS_H

struct s_player_appearance;
struct color3f;

/* Fills four colors and returns whether the unit should use them. In team games the team color comes first.
   With team_index NONE the first two colors are white. Outside a match the appearance decides whether to apply them. */
bool __fastcall game_engine_get_player_colors(
	s_player_appearance const *appearance, short team_index, color3f *colors);

#endif
