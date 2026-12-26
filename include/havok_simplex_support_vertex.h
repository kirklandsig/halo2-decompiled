/* The simplex subtracts second_placed from first in the first shape's frame.
   The support search wraps the vectors in s_havok_shape_pair_support_view. */

#ifndef HAVOK_SIMPLEX_SUPPORT_VERTEX_H
#define HAVOK_SIMPLEX_SUPPORT_VERTEX_H

#include <xmmintrin.h>
#include "layout_checks.h"

struct s_havok_simplex_support_vertex
{
	__m128 first;
	__m128 second;
	__m128 second_placed;
};

// The search keeps the second support point in both local frames so it can subtract points
// in the first frame and still recover the original pair.
struct s_havok_shape_pair_support
{
	__m128 first;
	__m128 second;
	__m128 second_placed;
};

class c_havok_support_shape;

class c_havok_pair_support_query
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;

	void havok_pair_get_support_points(__m128 const *direction, s_havok_shape_pair_support *out) const;
};

struct s_havok_support_simplex;

class c_havok_simplex_builder
{
public:
	char unknown0[0x48];
	s_havok_support_simplex *simplex;
	char unknown4c[4];
	__m128 *differences;

	void add(s_havok_simplex_support_vertex const *vertex);
};

CHECK_SIZE(s_havok_shape_pair_support, 0x30);
CHECK_SIZE(s_havok_simplex_support_vertex, 0x30);

#endif
