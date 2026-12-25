/* Draws the bitmap widgets of the hud: places the image at its anchor, turns and scales it, and gives the
   shader the colors the widget asks for (score colors, shield layers or zone icons). */

#ifndef NEW_HUD_BITMAP_DRAWING_H
#define NEW_HUD_BITMAP_DRAWING_H

#include "base_definitions.h"

/* Places the bitmap relative to the anchor at +0x1c using the layout offsets and pivots from +0x34 and the
   transform at +0x58. */
void __fastcall new_hud_draw_bitmap_widget(
	long local_player_index, byte const *status_data, byte const *widget_data, real const *widget_inputs);

#endif
