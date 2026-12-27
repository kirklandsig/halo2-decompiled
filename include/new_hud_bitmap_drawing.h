/* Draws HUD bitmap widgets. Images can repeat for each shield layer or zone, or have mirrored copies to
   the right and below. */

#ifndef NEW_HUD_BITMAP_DRAWING_H
#define NEW_HUD_BITMAP_DRAWING_H

#include "base_definitions.h"

struct s_hud_player_status;
struct s_new_hud_bitmap_widget;
struct color4f;

/* Draws the s_new_hud_bitmap_widget at its anchor using four inputs and colors from s_hud_player_status.
   Skips widgets with no shader or no image. */
void __fastcall new_hud_draw_bitmap_widget(
	long local_player_index, s_hud_player_status const *status,
	s_new_hud_bitmap_widget const *widget, color4f const *widget_inputs);

#endif
