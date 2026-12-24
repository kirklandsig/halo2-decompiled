/* PROJECTION_AXIS.H: the axis a plane is projected along */

#ifndef PROJECTION_AXIS_H
#define PROJECTION_AXIS_H

#include "real_math_types.h"
#include <math.h>

/* the axis (0 to 2) of the vector's largest component: the text of 0x120850, which retail calls in some functions and
   expands in others (0x1dea00, 0x184440) */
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
