/* Draws the overlay widgets of the hud: screen effects that cover the whole view and are centered on an
   anchor. */

#ifndef NEW_HUD_OVERLAY_DRAWING_H
#define NEW_HUD_OVERLAY_DRAWING_H

struct s_new_hud_overlay_widget;
struct color4f;

/* Draws the screen effect of an overlay widget for the current layout size, with the image of the player's
   hud style. */
void __fastcall new_hud_draw_overlay_widget(
	s_new_hud_overlay_widget const *widget, long local_player_index, color4f const *widget_inputs);

#endif
