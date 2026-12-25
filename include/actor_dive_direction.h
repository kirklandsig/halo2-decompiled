/* Chooses the side to which an actor dives out of the way of a hazard. */

#ifndef ACTOR_DIVE_DIRECTION_H
#define ACTOR_DIVE_DIRECTION_H

#include "base_definitions.h"

struct point2f;

/* Returns true if the chosen dive clears the hazard or one of two possible dives is better. */
bool __stdcall actor_choose_dive_side(
	long actor_index, short *side, real *distance, point2f *heading, bool *is_over_drop);

#endif
