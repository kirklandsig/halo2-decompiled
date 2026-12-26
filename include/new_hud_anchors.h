/* HUD widgets start at a corner of the view, its center or the primary weapon's lock target. */

#ifndef NEW_HUD_ANCHORS_H
#define NEW_HUD_ANCHORS_H

struct point2f;

/* Writes the anchor in screen pixels. In first person the center follows the unshifted aim height.
   Other anchors besides the corners and center go off screen if the lock target cannot be projected. */
void __fastcall new_hud_get_anchor_position(long anchor, point2f *point);

#endif
