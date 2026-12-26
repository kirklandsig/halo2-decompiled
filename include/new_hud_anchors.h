/* HUD widgets start at a corner of the view, its center or the primary weapon's lock target. */

#ifndef NEW_HUD_ANCHORS_H
#define NEW_HUD_ANCHORS_H

struct point2f;

/* Writes the anchor in screen pixels. In first person the center follows the unshifted aim height
   if the player's unit exists and the aim point projects onto the screen.
   Other anchors follow the primary weapon's target while locking on or locked, and go off screen
   without a target or if projection fails. */
void __fastcall new_hud_get_anchor_position(long anchor, point2f *point);

#endif
