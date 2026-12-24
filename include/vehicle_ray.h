/* A ray and what it hit, for the ray casts in the physics world around a vehicle. The test of whether a
   point lies in something solid takes the same record and reads only its point. */

#ifndef VEHICLE_RAY_H
#define VEHICLE_RAY_H

#include "real_math_types.h"

/* The bounded query clamps point and point + vector to the world bounds. On a hit, t is the fraction
   along that clamped segment and normal is the surface normal. On a miss, t is FLT_MAX. */
struct s_vehicle_ray
{
	point3f point;
	vector3f vector;
	real t;
	vector3f normal;
};
typedef char assert_s_vehicle_ray_size[(sizeof(s_vehicle_ray) == 0x28) ? 1 : -1];

#endif
