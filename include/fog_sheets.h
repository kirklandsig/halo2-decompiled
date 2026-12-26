/* Drawing drifting fog sheets over the view. */

#ifndef FOG_SHEETS_H
#define FOG_SHEETS_H

/* Builds depth-clipped sheets for later or directly on screen. With only composite_to_screen,
   draws the saved sheets. Resets depth clipping even when there are no visible sheets. */
void __fastcall fog_sheets_draw(bool build_sheets, bool composite_to_screen);

#endif
