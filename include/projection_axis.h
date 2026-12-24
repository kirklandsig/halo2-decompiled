/* Picks the axis along which to project a plane to two dimensions, so that it keeps the largest area. */

#ifndef PROJECTION_AXIS_H
#define PROJECTION_AXIS_H

#include "real_math_types.h"
#include <math.h>

/* The axis (0 to 2) of the vector's largest component by size; of equal ones the last axis wins. It does the
   same as vector3f_get_dominant_axis and exists to match the original's code in
   collision_bsp_find_leaf_surface and breakable_surface_play_effects. */
static inline short vector3f_projection_axis(vector3f const *v)
{
	real x = (real)fabs(v->i);
	real y = (real)fabs(v->j);
	real z = (real)fabs(v->k);

	if (z >= y && z >= x)
		return 2;
	if (y >= x)
		return 1;
	return 0;
}

#endif
