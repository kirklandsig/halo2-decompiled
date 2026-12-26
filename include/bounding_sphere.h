/* A sphere that holds a list of points. */

#ifndef BOUNDING_SPHERE_H
#define BOUNDING_SPHERE_H

#include "base_definitions.h"

union point3f;

/* Centers a sphere between the two points farthest apart and makes its radius reach all the points. The
   result holds them all but is not always the smallest such sphere. With no points the center is
   the origin and the radius is zero. With one point the center is that point and the radius is zero. */
void __fastcall bounding_sphere_from_points(point3f const *points, long count, point3f *center, real *radius);

#endif
