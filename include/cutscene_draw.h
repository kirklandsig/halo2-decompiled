/* Draws what a cutscene lays over the picture: the letterbox bars, the titles and the subtitle. */

#ifndef CUTSCENE_DRAW_H
#define CUTSCENE_DRAW_H

/* Draws the bars, fading titles and subtitle. A current or pending window screen suppresses the bars.
   Titles waiting to appear have negative ticks and are transparent. */
void __fastcall cutscene_draw_overlay(void);

#endif
