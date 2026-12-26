/* A multiray shape holds an array of line segments. Each cast tests one segment against
   a convex shape and returns a local surface normal and a fraction along the segment. */

#ifndef HAVOK_MULTIRAY_SHAPE_H
#define HAVOK_MULTIRAY_SHAPE_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "havok_query_transform.h"

enum { k_havok_ray_length_lane = 3 };

struct s_havok_multiray_shape
{
	char unknown0[0x10];
	s_havok_segment const *rays; // The fourth component of each start point holds the ray length.
	int ray_count;
};

/* The convex shape takes both endpoints in its local frame. The multiray agent passes
   a null filter, so the cast needs no collision filter word. */
struct s_havok_multiray_cast_input
{
	__m128 from;
	__m128 to;
	long collision_filter;
	long filter; /* Address of the optional ray filter. */
};

/* The caller sets fraction to the limit of the search. A hit replaces it with the fraction
   at the intersection, where zero is the start and one is the end. */
struct s_havok_multiray_cast_output
{
	__m128 normal;
	long key; /* Space for the shape key. The multiray agent uses only normal and fraction. */
	float fraction;
	char unknown18[8];
};

CHECK_OFFSET(s_havok_multiray_cast_input, collision_filter, 0x20);
CHECK_OFFSET(s_havok_multiray_cast_output, key, 0x10);
CHECK_OFFSET(s_havok_multiray_cast_output, fraction, 0x14);
CHECK_OFFSET(s_havok_multiray_shape, rays, 0x10);
CHECK_OFFSET(s_havok_multiray_shape, ray_count, 0x14);

#endif
