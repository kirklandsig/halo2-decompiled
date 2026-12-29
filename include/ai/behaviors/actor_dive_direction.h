/* Chooses the side to which an actor dives out of the way of a hazard. */

#ifndef ACTOR_DIVE_DIRECTION_H
#define ACTOR_DIVE_DIRECTION_H

#include "base_definitions.h"

struct point2f;

/* Writes the dive animation's distance, the heading into danger and the side relative to that heading.
   The side is _evade_left, _evade_right, _evade_either_side or NONE if neither is possible.
   A nonpositive distance leaves the heading undefined. The paths to the left and right require walkable
   ground, so is_over_drop stays false. Returns true if the landing clears the
   predicted hazard path or beats the other feasible side by more than 0.3 units of clearance. An urgent
   dive can still use a side returned with false. */
bool __stdcall actor_choose_dive_side(
	long actor_index, short *side, real *distance, point2f *heading, bool *is_over_drop);

#endif
