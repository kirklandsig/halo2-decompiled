#ifndef HAVOK_QUERY_TRANSFORM_H
#define HAVOK_QUERY_TRANSFORM_H

#include <xmmintrin.h>

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;

	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
};

#endif
