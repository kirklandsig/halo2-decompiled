/* Independently recovered segment/sphere predicate at retail segment_intersects_sphere. */
#ifndef SEGMENT_SPHERE_H
#define SEGMENT_SPHERE_H

#include "real_math_types.h"

/* direction is the full segment displacement, not a unit vector.
   Retail subtracts the sphere's center from segment_start before the quadratic test. */
bool segment_intersects_sphere(point3f const *segment_start, vector3f const *direction,
    point3f const *sphere_origin, real radius);

#endif
