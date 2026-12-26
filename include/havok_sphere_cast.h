/* A ray in local coordinates tests for entry into a sphere centred at the origin. */

#ifndef HAVOK_SPHERE_CAST_H
#define HAVOK_SPHERE_CAST_H

#include "layout_checks.h"
#include <xmmintrin.h>

/* The cast returns its one-byte result through a hidden pointer. */
struct s_havok_sphere_cast_answer
{
	char value;
	s_havok_sphere_cast_answer(bool hit) : value((char)hit) {}
};

/* The caller supplies both endpoints in the sphere frame. */
struct s_havok_sphere_cast_segment
{
	__m128 start;
	__m128 end;
};

/* The caller supplies space for the first entry along the segment. */
struct s_havok_sphere_ray_hit
{
	__m128 normal; /* Outward in local coordinates. */
	long part; /* NONE for a sphere. */
	float fraction; /* Zero at the start, one at the end. */
};

/* The cast needs only the start of the sphere object through its radius. */
class c_havok_sphere_cast_view
{
public:
	char shape_header[0xc];
	float radius;

	/* Return true and overwrite the hit for entry fractions in [0, 1). Tangents and rays starting
	   inside the sphere miss and leave the hit alone. */
	s_havok_sphere_cast_answer havok_sphere_cast_segment(s_havok_sphere_cast_segment const *segment,
		s_havok_sphere_ray_hit *hit) const;
};

CHECK_SIZE(c_havok_sphere_cast_view, 0x10);
CHECK_OFFSET(c_havok_sphere_cast_view, radius, 0xc);

#endif
