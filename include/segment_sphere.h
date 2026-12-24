/* Collision queries use this test to skip objects whose bounding spheres the segment misses. */

#ifndef SEGMENT_SPHERE_H
#define SEGMENT_SPHERE_H

#include "real_math_types.h"

/* The vector direction includes the segment's length. Adding it to segment_start gives the far endpoint.
   The quadratic test measures the start relative to the sphere's center. A segment hits
   if it starts inside or enters the sphere. Touching the surface alone is a miss. */
bool segment_intersects_sphere(point3f const *segment_start, vector3f const *direction,
    point3f const *sphere_origin, real radius);

#endif
