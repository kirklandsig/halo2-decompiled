/* HUD widgets start at a corner of the view, its center or the primary weapon's lock target. */

#ifndef NEW_HUD_ANCHORS_H
#define NEW_HUD_ANCHORS_H

struct point2f;

/* Writes the anchor in screen pixels: a corner of the safe area or its middle. In first person, if the player's
   unit exists, the center takes its height from a point ahead of the camera that is lowered by the camera's
   deviation (s_camera_observer_view), as long as that point projects onto the screen.
   Values outside e_hud_anchor follow the primary weapon's target while locking on or locked, and go off screen
   without a target or if projection fails. */
void __fastcall new_hud_get_anchor_position(long anchor, point2f *point);

#endif
