// @flags /O2 /Ob1 /arch:SSE /Gr
/* A sphere that holds a list of points. */

#include "base_definitions.h"
#include <xmmintrin.h>
#include <math.h>
#include "globals.h"
#include "bounding_sphere.h"

// Centers a sphere between the two points farthest apart and makes its radius reach all the points. The
// result holds them all but is not always the smallest such sphere. With no points it is an empty sphere at
// the origin.
// @retail 0x1df080
void bounding_sphere_from_points(point3f const *points, long count, point3f *center, real *radius)
{
	long second = 0;
	long first = 0;
	real maximum_distance_squared = 0.0f;
	if (count > 1)
	{
		for (long i = 0; i < count; ++i)
		{
			for (long j = i + 1; j < count; ++j)
			{
				vector3f delta;
				vector3d_from_points3d(&points[j], &points[i], &delta);
				real distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				if (distance_squared > maximum_distance_squared)
				{
					maximum_distance_squared = distance_squared;
					second = j;
					first = i;
				}
			}
		}

		real initial_radius = (real)sqrt(maximum_distance_squared) * 0.5f;
		point3f midpoint;
		midpoint.x = (points[second].x + points[first].x) * 0.5f;
		midpoint.y = (points[second].y + points[first].y) * 0.5f;
		midpoint.z = (points[second].z + points[first].z) * 0.5f;
		*center = midpoint;

		// A third point can lie outside the sphere through the farthest pair.
		real larger_radius = 0.0f;
		for (long i = 0; i < count; ++i)
		{
			real x = center->x - points[i].x;
			real y = center->y - points[i].y;
			real z = center->z - points[i].z;
			real distance = (real)sqrt(x * x + y * y + z * z);
			if (distance > initial_radius && distance > larger_radius)
				larger_radius = distance;
		}
		if (larger_radius > 0.0f)
			*radius = larger_radius;
		else
			*radius = initial_radius;
	}
	else
	{
		*radius = 0.0f;
		if (count == 0)
			*center = *g_real_math_origin3d;
		else
			*center = points[0];
	}
}
