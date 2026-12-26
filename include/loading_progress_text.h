/* The loading screen shows a localized label and a whole percentage in white with a dark shadow. */

#ifndef LOADING_PROGRESS_TEXT_H
#define LOADING_PROGRESS_TEXT_H

#include "base_definitions.h"

/* Centers the label and percentage in the safe area. The fraction copied (0 to 1) is converted to a percentage
   by dropping fractional percentage points. */
void __stdcall loading_progress_on_frame_draw(real const *progress);

#endif
