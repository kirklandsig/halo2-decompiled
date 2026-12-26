/* The simplex subtracts second_placed from first in the first shape's frame.
   s_havok_shape_pair_support wraps each vector for the support search. */

#ifndef HAVOK_SIMPLEX_SUPPORT_VERTEX_H
#define HAVOK_SIMPLEX_SUPPORT_VERTEX_H

#include <xmmintrin.h>

struct s_havok_simplex_support_vertex
{
	__m128 first;
	__m128 second;
	__m128 second_placed;
};

#endif
