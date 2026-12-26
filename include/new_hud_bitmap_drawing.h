/* HUD images can repeat for each shield layer or zone, or have mirrored copies to the right and below. */

#ifndef NEW_HUD_BITMAP_DRAWING_H
#define NEW_HUD_BITMAP_DRAWING_H

#include "base_definitions.h"

/* Places the s_new_hud_bitmap_widget at its anchor using four inputs and colors from s_hud_player_status.
   Skips widgets with no shader or no image. */
void __fastcall new_hud_draw_bitmap_widget(
	long local_player_index, byte const *status_data, byte const *widget_data, real const *widget_inputs);

#endif
