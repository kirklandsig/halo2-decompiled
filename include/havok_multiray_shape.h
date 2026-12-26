#ifndef HAVOK_MULTIRAY_SHAPE_H
#define HAVOK_MULTIRAY_SHAPE_H

#include <xmmintrin.h>
#include "layout_checks.h"

// The fourth component of the start point holds the ray length.
struct s_havok_multiray_agent_ray
{
	__m128 start;
	__m128 end;
};

struct s_havok_multiray_shape
{
	char unknown0[0x10];
	s_havok_multiray_agent_ray const *rays;
	int ray_count;
};

CHECK_OFFSET(s_havok_multiray_shape, rays, 0x10);
CHECK_OFFSET(s_havok_multiray_shape, ray_count, 0x14);

#endif
