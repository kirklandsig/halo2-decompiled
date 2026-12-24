/* The types that quaternion_and_segment_math.cpp works on: a transform made with a quaternion, and a box. */

#ifndef QUATERNION_AND_SEGMENT_MATH_H
#define QUATERNION_AND_SEGMENT_MATH_H

#include "real_math_types.h"

/* A point is scaled and rotated first and then moved by the position. */
struct real_quaternion_transform
{
	quaternionf rotation;
	point3f position;
	real scale;
};

/* A box along the axes, with its lower and upper bound on each. */
struct box3f
{
	real x0, x1;
	real y0, y1;
	real z0, z1;
};

#endif
