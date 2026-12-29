/* Finds the screen point that anchors a HUD widget. It can be a corner of the safe area (the part a TV
   shows without clipping), the HUD center or the primary weapon's lock target. */

#ifndef NEW_HUD_ANCHORS_H
#define NEW_HUD_ANCHORS_H

struct point2f;

/* Writes the anchor in screen pixels: a corner of the safe area or its middle. In first person, if the player's
   unit exists, the center takes its height from a point ahead of the camera that is lowered by the camera's
   deviation (s_camera_observer_view), as long as that point projects onto the screen.
   Values outside e_hud_anchor require a nonnull g_new_hud_state->current_status. They follow the primary
   weapon's stored target position while locking on or locked. Otherwise, or if projection fails, they go off screen. */
void __fastcall new_hud_get_anchor_position(long anchor, point2f *point);

#endif
