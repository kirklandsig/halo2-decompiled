/* Draws a bitmap in the colors of a player, for the player icons of the score rows. */

#ifndef NEW_HUD_PLAYER_ICON_H
#define NEW_HUD_PLAYER_ICON_H

#include "base_definitions.h"

struct point2f;
struct s_bitmap_quad_bounds;

inline void __fastcall point2f_set(point2f *point, real x, real y);

/* Draws a whole bitmap inside a rectangle of the screen, in the colors of a player. Draws nothing when a
   tag or the player is missing or the opacity is zero or less. */
void __fastcall new_hud_draw_player_icon(
	s_bitmap_quad_bounds const *bounds, long shader_index, long bitmap_tag_index, long bitmap_index,
	long player_index, real opacity);

#endif
