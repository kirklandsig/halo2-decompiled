/* The loading screen shows a localized label and a whole percentage in white with a dark shadow. */

#ifndef LOADING_PROGRESS_TEXT_H
#define LOADING_PROGRESS_TEXT_H

#include "base_definitions.h"

/* The callback receives the fraction copied, from 0 to 1. */
void __stdcall loading_progress_on_frame_draw(real const *progress);

#endif
