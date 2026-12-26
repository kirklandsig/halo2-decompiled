/* A ray and what it hit, for the ray casts in the physics world around a vehicle. The test of whether a
   point lies in something solid takes the same record and reads only its point. */

#ifndef VEHICLE_RAY_H
#define VEHICLE_RAY_H

#include "real_math_types.h"
#include "layout_checks.h"

/* The bounded query clamps point and point + vector to the query volume's bounds.
   It keeps the nearest hit before the far endpoint whose normal faces against the original vector.
   On a hit, t is the fraction along the clamped segment. On a miss, t is FLT_MAX and normal is unchanged. */
struct s_vehicle_ray
{
	point3f point;
	vector3f vector;
	real t;
	vector3f normal;
};
CHECK_SIZE(s_vehicle_ray, 0x28);

#endif
