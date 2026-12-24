/* A ray and what it hit, for the ray casts in the physics world around a vehicle. The test of whether a
   point lies in something solid takes the same record and reads only its point. */

#ifndef VEHICLE_RAY_H
#define VEHICLE_RAY_H

#include "real_math_types.h"

/* The ray starts at point and ends at point + vector. A query writes t, the fraction of the vector at which
   the ray hit something, and the normal of the surface there. */
struct s_vehicle_ray
{
	point3f point;
	vector3f vector;
	real t;
	vector3f normal;
};
typedef char assert_s_vehicle_ray_size[(sizeof(s_vehicle_ray) == 0x28) ? 1 : -1];

#endif
