/* A HUD overlay covers the view with a screen effect centered on the offset anchor. */

#ifndef NEW_HUD_OVERLAY_DRAWING_H
#define NEW_HUD_OVERLAY_DRAWING_H

struct s_new_hud_overlay_widget;
struct color4f;

/* Draws the effect for this layout with four widget inputs and the image for the player's style.
   A missing effect skips the draw. A missing image passes NONE to the effect. */
void __fastcall new_hud_draw_overlay_widget(
	s_new_hud_overlay_widget const *widget, long local_player_index, color4f const *widget_inputs);

#endif
