/* Draws HUD bitmap widgets. Images can repeat for each shield layer or zone, or have mirrored copies to
   the right and below. A zone is a territory of the Territories game type. */

#ifndef NEW_HUD_BITMAP_DRAWING_H
#define NEW_HUD_BITMAP_DRAWING_H

#include "base_definitions.h"

struct s_hud_player_status;
struct s_new_hud_bitmap_widget;
struct color4f;

/* Draws the s_new_hud_bitmap_widget at its anchor with colors from s_hud_player_status. widget_inputs holds
   the four numbers that the widget selects for its functions and shader (e_hud_widget_input), not a color.
   Skips widgets with no shader or no image. */
void __fastcall new_hud_draw_bitmap_widget(
	long local_player_index, s_hud_player_status const *status,
	s_new_hud_bitmap_widget const *widget, color4f const *widget_inputs);

#endif
