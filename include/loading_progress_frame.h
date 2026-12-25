/* While a map loads without a movie, the game draws the progress text on a dark blue background. */

#ifndef LOADING_PROGRESS_FRAME_H
#define LOADING_PROGRESS_FRAME_H

#include "base_definitions.h"

/* All packets received in this frame share one timestamp. The callback gets the fraction copied. */
void __fastcall loading_progress_frame_draw(real progress);

#endif
