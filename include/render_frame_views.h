/* Draws a frame of the game: sets up a view for each local player and one for the interface, draws them
   and shows the finished picture. */

#ifndef RENDER_FRAME_VIEWS_H
#define RENDER_FRAME_VIEWS_H

/* Builds a single full screen view and renders the interface without player views. */
void __fastcall render_draw_interface_only(void);

/* Draws the game's views or just the interface and waits for the vertical blank. The picture is shown only
   when no frames are left to wait for the texture and geometry caches. */
void __fastcall render_draw_and_present_frame(void);

#endif
