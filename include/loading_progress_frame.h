/* While a map loads without a movie, the game draws the progress text on a dark blue background. */

#ifndef LOADING_PROGRESS_FRAME_H
#define LOADING_PROGRESS_FRAME_H

#include "base_definitions.h"

/* Services the network, draws the fraction copied (0 to 1) and presents the frame at vertical blank. All
   packets received here share a timestamp. */
void __fastcall loading_progress_frame_draw(real progress);

#endif
