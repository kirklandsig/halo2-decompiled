/* Letterbox bars, titles and subtitles drawn over a cutscene. */

#ifndef CUTSCENE_DRAW_H
#define CUTSCENE_DRAW_H

/* Draws nothing without cutscene state. A current or pending window screen hides only the bars.
   Titles with negative ticks are transparent. A title with empty bounds uses the default HUD rectangle. */
void __fastcall cutscene_draw_overlay(void);

#endif
