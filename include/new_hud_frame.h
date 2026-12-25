/* Draws the hud of the local player whose view is being rendered: the widgets, the motion sensor, the game
   mode's own display, the warning icons and the hints. */

#ifndef NEW_HUD_FRAME_H
#define NEW_HUD_FRAME_H

struct color3f;

/* While textures or text are loading, the HUD draws the last fully loaded status for this player. The
   current zoom step still determines whether to hide the motion sensor. */
void __fastcall new_hud_render_current_view(void);

extern color3f const g_motion_sensor_blip_color_table[9];

#endif
