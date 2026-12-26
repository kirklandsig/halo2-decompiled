/* The loading screen shows a localized label and a whole percentage in white with a dark shadow. */

#ifndef LOADING_PROGRESS_TEXT_H
#define LOADING_PROGRESS_TEXT_H

#include "base_definitions.h"

/* Centers the line horizontally in a rectangle starting 200 pixels below the top of the safe area.
   Converts the fraction copied (0 to 1) to a percentage by dropping fractional percentage points. */
void __stdcall loading_progress_on_frame_draw(real const *progress);

#endif
