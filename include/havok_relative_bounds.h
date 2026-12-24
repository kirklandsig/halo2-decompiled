// Each side of a pair query has a shape, key, placement and parent. The query bounds the first shape
// in the second side's frame and expands the box by the query tolerance.
// havok_compute_swept_bounds also extends the box along the path of the cast.

#ifndef HAVOK_RELATIVE_BOUNDS_H
#define HAVOK_RELATIVE_BOUNDS_H
#include <xmmintrin.h>

struct s_havok_relative_bounds
{
	__m128 minimum;
	__m128 maximum;
};

void __cdecl havok_compute_swept_bounds(void const *a, void const *b, void const *input, s_havok_relative_bounds *bounds);
void __cdecl havok_compute_relative_bounds(void const *a, void const *b, void const *input, s_havok_relative_bounds *bounds);

#endif
