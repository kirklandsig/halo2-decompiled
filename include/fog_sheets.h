/* Draws the drifting sheets of fog over a view: chooses which of their full screen passes run. */

#ifndef FOG_SHEETS_H
#define FOG_SHEETS_H

/* The renderer can build depth-clipped fog sheets, composite saved sheets or do both in one call. */
void __fastcall fog_sheets_draw(bool build_sheets, bool composite_to_screen);

#endif
