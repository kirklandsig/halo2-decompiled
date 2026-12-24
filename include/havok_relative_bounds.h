#ifndef HAVOK_RELATIVE_BOUNDS_H
#define HAVOK_RELATIVE_BOUNDS_H
// The bounds of one side of a pair query (a shape, a key, a placement and a
// parent side) taken into the other side's frame and widened by the query's
// tolerance; havok_compute_swept_bounds also stretches them along the query's path.
#include <xmmintrin.h>

// a box given by its two corners
struct s_havok_relative_bounds
{
	__m128 minimum;
	__m128 maximum;
};

void __cdecl havok_compute_swept_bounds(void const *a, void const *b, void const *input, s_havok_relative_bounds *bounds);
void __cdecl havok_compute_relative_bounds(void const *a, void const *b, void const *input, s_havok_relative_bounds *bounds);

#endif
