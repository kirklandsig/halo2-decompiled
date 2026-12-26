/* Chooses the side to which an actor dives out of the way of a hazard. */

#ifndef ACTOR_DIVE_DIRECTION_H
#define ACTOR_DIVE_DIRECTION_H

#include "base_definitions.h"

struct point2f;

/* Writes the animation distance and a side relative to the heading into danger. A side of NONE rules out
   a dive. The heading is undefined for a nonpositive distance. Both traces require ground, so is_over_drop
   stays false. Returns true for a clear landing or a decisive advantage over the other side. An urgent
   dive can still use a side returned with false. */
bool __stdcall actor_choose_dive_side(
	long actor_index, short *side, real *distance, point2f *heading, bool *is_over_drop);

#endif
