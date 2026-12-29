/* The loading screen shows a localized label and a whole percentage in white with a dark shadow. */

#ifndef LOADING_PROGRESS_TEXT_H
#define LOADING_PROGRESS_TEXT_H

#include "base_definitions.h"

/* Draws the loading label and the reported copy progress as a whole percentage.
   The line is centered horizontally in a rectangle starting 200 pixels below the top of the safe area.
   The input ranges from 0 to 1. The display drops fractional percentage points.
   The map copier reports 1 while it cleans up, so the screen can show 100 percent even after a failed or
   canceled copy. */
void __stdcall loading_progress_on_frame_draw(real const *progress);

#endif
