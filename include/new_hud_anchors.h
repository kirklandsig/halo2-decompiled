/* Finds the screen points that hud widgets are placed from: the corners of the view, its center, or the
   target a weapon locks on to. */

#ifndef NEW_HUD_ANCHORS_H
#define NEW_HUD_ANCHORS_H

struct point2f;

/* Gives the point on the screen of an anchor (e_hud_anchor in hud_widgets.h). */
void __fastcall new_hud_get_anchor_position(long anchor, point2f *point);

#endif
