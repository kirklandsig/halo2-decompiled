/* Drawing the current movie frame and updating beam shader inputs. */

#ifndef BINK_FRAME_DISPLAY_H
#define BINK_FRAME_DISPLAY_H

#include "base_definitions.h"

/* The callback that gives shaders their inputs from a queued effect beam; render_world_view installs it.
   track is the beam's index in the queue. */
real __stdcall effect_beam_on_shader_input(long beam_index, long type);

/* Draws the current frame of the movie, centered on the screen at the movie's own size, or stretched over
   the whole screen if bit 4 of the player's flags is set. */
void __fastcall bink_render_movie_quad(void);

#endif
