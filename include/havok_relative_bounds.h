/* Bound the first shape in the reference body's frame, allowing for the query tolerance. */

#ifndef HAVOK_RELATIVE_BOUNDS_H
#define HAVOK_RELATIVE_BOUNDS_H

#include <xmmintrin.h>

/* The tree query uses these corners to select candidate children. */
struct s_havok_relative_bounds
{
	__m128 minimum;
	__m128 maximum;
};

/* Rotate the full displacement from input into the reference body's frame. Extend the box on each
   axis in the direction of travel to include both ends of the path. */
void __cdecl havok_compute_swept_bounds(void const *first_body, void const *reference_body, void const *input,
	s_havok_relative_bounds *bounds);

/* Bound the first shape at its current placement. */
void __cdecl havok_compute_relative_bounds(void const *first_body, void const *reference_body, void const *input,
	s_havok_relative_bounds *bounds);

#endif
