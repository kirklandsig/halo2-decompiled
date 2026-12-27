/* Drawing drifting fog sheets over the view. */

#ifndef FOG_SHEETS_H
#define FOG_SHEETS_H

/* Draws drifting fog sheets over the view. With build_sheets set, builds depth-clipped sheets
   directly on screen if composite_to_screen is set, or saves their coverage for later otherwise.
   With only composite_to_screen set, draws the saved sheets. Skips drawing for a tag of NONE or 0
   or a nonpositive maximum amount. Always resets depth clipping. */
void __fastcall fog_sheets_draw(bool build_sheets, bool composite_to_screen);

#endif
