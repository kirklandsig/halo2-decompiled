/* A ray in local coordinates tests for entry into a sphere centered at the origin. */

#ifndef PHYSLIB_SPHERE_CAST_H
#define PHYSLIB_SPHERE_CAST_H

#include "layout_checks.h"
#include "physlib_query_transform.h"
#include <xmmintrin.h>

/* The cast returns its one-byte result through a hidden pointer. */
struct s_physlib_sphere_cast_answer
{
	char value;
	s_physlib_sphere_cast_answer(bool hit) : value((char)hit) {}
};

/* The caller supplies space for the first entry along the segment. */
struct s_physlib_sphere_ray_hit
{
	__m128 normal; /* Outward in local coordinates. */
	long part; /* NONE for a sphere. A collection replaces it with the key of the child that reports a hit. */
	float fraction; /* Zero at the start, one at the end. */
};

/* The cast needs only the start of the sphere object through its radius. */
class c_physlib_sphere_cast_view
{
public:
	char shape_header[0xc];
	float radius;

	/* Return true and overwrite the hit for entry fractions in [0, 1). Tangents and rays starting
	   inside the sphere miss and leave the hit alone. */
	s_physlib_sphere_cast_answer physlib_sphere_cast_segment(s_physlib_segment const *segment,
		s_physlib_sphere_ray_hit *hit) const;
};

CHECK_SIZE(c_physlib_sphere_cast_view, 0x10);
CHECK_OFFSET(c_physlib_sphere_cast_view, radius, 0xc);

#endif
