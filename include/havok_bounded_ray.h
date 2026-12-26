/* A ray clipped to a query box can ask the world's filter to test collection children. */

#ifndef HAVOK_BOUNDED_RAY_H
#define HAVOK_BOUNDED_RAY_H

#include <xmmintrin.h>

struct s_bounded_ray
{
	__m128 from;
	__m128 to;
	bool filter_children;
	long collision_filter;
};

#endif
