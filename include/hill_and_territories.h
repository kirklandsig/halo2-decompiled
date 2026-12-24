/* HILL_AND_TERRITORIES.H: the hill of the engine state at g_hill_game_state, which
   hill_and_territories.cpp defines and hill_game_engine.cpp also sets. */

#ifndef HILL_AND_TERRITORIES_H
#define HILL_AND_TERRITORIES_H

#include "real_math_types.h"

/* the hill: a polygon of 32 vertices on a closed spline through up to 16
   markers, inside a circle and a height range */
struct s_hill_polygon
{
	/* sets up the hill of the index (0x2bdc70, hill_and_territories.cpp) */
	void hill_set(long index);

	/* the markers (the spline's points) */
	long ids[16];
	/* the vertices each spline segment gets */
	long steps[8];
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
