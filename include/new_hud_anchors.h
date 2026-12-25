/* Finds the screen points that hud widgets are placed from: the corners of the view, its center, or the
   target a weapon locks on to. */

#ifndef NEW_HUD_ANCHORS_H
#define NEW_HUD_ANCHORS_H

struct point2f;

/* Anchors 0 to 3 are top right, top left, bottom left and bottom right. */
void __fastcall new_hud_get_anchor_position(long a, point2f *point);

#endif
