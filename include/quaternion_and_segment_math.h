/* QUATERNION_AND_SEGMENT_MATH.H: types for the quaternion and ray math */

#ifndef QUATERNION_AND_SEGMENT_MATH_H
#define QUATERNION_AND_SEGMENT_MATH_H

#include "real_math_types.h"

/* a quaternion rotation, a position and a uniform scale: 8 reals */
struct real_quaternion_transform
{
	quaternionf rotation;
	point3f position;
	real scale;
};

struct box3f
{
	real x0, x1;
	real y0, y1;
	real z0, z1;
};

#endif
