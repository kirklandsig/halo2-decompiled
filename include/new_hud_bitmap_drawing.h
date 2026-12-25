/* Draws the bitmap widgets of the hud: places the image at its anchor, turns and scales it, and gives the
   shader the colors the widget asks for (score colors, shield layers or zone icons). */

#ifndef NEW_HUD_BITMAP_DRAWING_H
#define NEW_HUD_BITMAP_DRAWING_H

#include "base_definitions.h"

/* Draws an s_new_hud_bitmap_widget in the colors that it selects from an s_hud_player_status. */
void __fastcall new_hud_draw_bitmap_widget(
	long local_player_index, byte const *status_data, byte const *widget_data, real const *widget_inputs);

#endif
