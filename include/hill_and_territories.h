/* King of the Hill uses the same 32 vertices to draw the ring and test players for scoring.
   The polygon is the first part of the state at g_hill_game_state. */

#ifndef HILL_AND_TERRITORIES_H
#define HILL_AND_TERRITORIES_H

#include "real_math_types.h"

/* Pairs of scenario markers define a closed spline. The enclosing circle and height range
   let the game reject distant players before it tests the edges of the polygon. */
struct s_hill_polygon
{
	/* Hill indices 0 through 7 select marker types 11 through 18. NONE clears the hill. */
	void hill_set(long index);

	/* Each pair of marker indices supplies one segment, in scenario order. */
	long ids[16];
	/* The step counts divide the 32 vertices among the segments. */
	long steps[8];
	/* This counts markers. A valid hill uses an even number from 4 through 16. */
	long count;
	point2f vertices[32];
	real center_x;
	real center_y;
	real center_z;
	real radius;
	real z_min;
	real z_max;
	real perimeter;
};

#endif
