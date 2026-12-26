/* Letterbox bars, titles and subtitles drawn over a cutscene. */

#ifndef CUTSCENE_DRAW_H
#define CUTSCENE_DRAW_H

/* Checks cutscene state before drawing bars and titles. Always calls the subtitle routine.
   A current or pending window screen hides only the bars.
   Titles with negative ticks are transparent. A title with empty bounds uses the default HUD rectangle. */
void __fastcall cutscene_draw_overlay(void);

#endif
