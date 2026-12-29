/* A multiray shape holds an array of line segments. Each cast tests one segment against
   a convex shape and returns a local surface normal and a fraction along the segment. */

#ifndef PHYSLIB_MULTIRAY_SHAPE_H
#define PHYSLIB_MULTIRAY_SHAPE_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "physlib_query_transform.h"

enum { k_physlib_ray_length_lane = 3 };

struct s_physlib_multiray_shape
{
	char unknown0[0x10];
	s_physlib_segment const *rays; // The fourth component of each start point holds the ray length.
	int ray_count;
};

/* The convex shape's cast_ray takes both endpoints in its local frame.
   The multiray agent sets filter to zero. The cast then needs no collision_filter value,
   so the agent leaves it unset. */
struct s_physlib_multiray_cast_input
{
	__m128 from;
	__m128 to;
	long collision_filter;
	long filter; /* Address of the optional ray filter. */
};

/* The caller sets fraction to the limit of the search. A hit replaces it with the fraction
   at the intersection, where zero is the start and one is the end. */
struct s_physlib_multiray_cast_output
{
	__m128 normal;
	long key; /* Space for the shape key. The multiray agent uses only normal and fraction. */
	float fraction;
	char unknown18[8];
};

CHECK_OFFSET(s_physlib_multiray_cast_input, collision_filter, 0x20);
CHECK_OFFSET(s_physlib_multiray_cast_output, key, 0x10);
CHECK_OFFSET(s_physlib_multiray_cast_output, fraction, 0x14);
CHECK_OFFSET(s_physlib_multiray_shape, rays, 0x10);
CHECK_OFFSET(s_physlib_multiray_shape, ray_count, 0x14);

#endif
