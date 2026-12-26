/* Collision queries express one shape in another's frame and rotate directions without translation. */

#ifndef HAVOK_QUERY_TRANSFORM_H
#define HAVOK_QUERY_TRANSFORM_H

#include <xmmintrin.h>

enum { k_havok_query_axis_count = 3 };

/* A query placement consists of three rotation columns and an origin. */
struct c_query_transform
{
	__m128 axes[k_havok_query_axis_count];
	__m128 position;

	/* Express the source placement in the reference frame. The result must be separate from reference. */
	void inverse_product(const c_query_transform *reference, const c_query_transform *source);
};

/* The query keeps the rotated direction here. Only the rotation columns contribute. */
struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
	/* The inverse uses the transpose, so the axes must be orthonormal. */
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

#endif
