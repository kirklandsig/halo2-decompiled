/* Multiplayer games use scenario markers to locate objectives and pair teleporter entrances
   with exits. A search can filter the markers by three keys and by distance from a point. */

#ifndef MARKER_SEARCH_H
#define MARKER_SEARCH_H

#include "base_definitions.h"

union point3f;

/* Returns the number of indices written in scenario order, up to maximum_count. NONE matches any key. The last
   key pairs teleporters or selects a numbered objective. With a point, a nonnegative radius limits 3D distance
   and a positive height limits vertical distance, both in world units. A single slot keeps the first match. */
long marker_find_matching(
	point3f const *point, real height, short marker_type, short team_designator, short marker_number,
	long maximum_count, long *results, real radius);

#endif
