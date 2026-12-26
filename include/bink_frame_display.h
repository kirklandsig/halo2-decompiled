/* Drawing the current movie frame. */

#ifndef BINK_FRAME_DISPLAY_H
#define BINK_FRAME_DISPLAY_H

#include "base_definitions.h"

/* Draws the current frame of the movie, centered on the screen at the movie's own size, or stretched over
   the whole screen if bit 4 of g_movie_player_state.flags is set. */
void __fastcall bink_render_movie_quad(void);

#endif
