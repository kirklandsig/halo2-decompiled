/* Collision queries use this test to skip objects whose bounding spheres the segment misses. */

#ifndef SEGMENT_SPHERE_H
#define SEGMENT_SPHERE_H

#include "real_math_types.h"

/* Returns true if the segment starts inside or enters the sphere before its end.
   The far endpoint is segment_start + displacement. A tangent or a touch at the end misses. */
bool segment_intersects_sphere(point3f const *segment_start, vector3f const *displacement,
	point3f const *sphere_origin, real radius);

#endif
