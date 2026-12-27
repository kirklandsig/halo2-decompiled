/* Letterbox bars, titles and subtitles drawn over a cutscene. */

#ifndef CUTSCENE_DRAW_H
#define CUTSCENE_DRAW_H

/* Draws the letterbox bars, fading titles and subtitle. Skips bars and titles if cutscene
   state is absent, but always calls the subtitle routine. A current or pending window screen
   hides only the bars. Titles with negative ticks are transparent. A title with empty bounds
   uses the default HUD rectangle. */
void __fastcall cutscene_draw_overlay(void);

#endif
