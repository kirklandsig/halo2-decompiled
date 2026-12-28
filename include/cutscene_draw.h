/* Letterbox bars, titles and subtitles drawn over a cutscene. */

#ifndef CUTSCENE_DRAW_H
#define CUTSCENE_DRAW_H

/* Draws the letterbox bars, fading titles and subtitle. Skips bars and titles if cutscene
   state is absent, but always calls the subtitle routine. An open or queued screen of the window
   manager, such as a menu or a dialog, hides only the bars. A title that still waits to appear has
   negative ticks (s_title_state) and is transparent. A title with empty bounds uses the default
   HUD rectangle. */
void __fastcall cutscene_draw_overlay(void);

#endif
