#ifndef HAVOK_MULTIRAY_SHAPE_H
#define HAVOK_MULTIRAY_SHAPE_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "havok_query_transform.h"

struct s_havok_multiray_shape
{
	char unknown0[0x10];
	s_havok_segment const *rays; // The fourth component of each start point holds the ray length.
	int ray_count;
};

/* The convex shape takes both endpoints in its local frame. */
struct s_havok_multiray_cast_input
{
	__m128 from;
	__m128 to;
	long field_20;
	long filter;
};

struct s_havok_multiray_cast_output
{
	__m128 normal;
	float field_10;
	float fraction;
	char unknown18[8];
};

CHECK_OFFSET(s_havok_multiray_shape, rays, 0x10);
CHECK_OFFSET(s_havok_multiray_shape, ray_count, 0x14);

#endif
