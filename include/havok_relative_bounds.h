/* Bound the first shape in the reference body's frame, allowing for the query tolerance.
   The two bodies are the sides of a collision pair, each with a shape and its placement. */

#ifndef HAVOK_RELATIVE_BOUNDS_H
#define HAVOK_RELATIVE_BOUNDS_H

#include <xmmintrin.h>

/* The tree query uses these corners to select candidate children. */
struct s_havok_relative_bounds
{
	__m128 minimum;
	__m128 maximum;
};

/* Gives the box of the first shape over its whole path in the reference body's frame. The full displacement
   from input is rotated into that frame, and the box extends on each axis in the direction of travel
   to include both ends of the path. */
void __cdecl havok_compute_swept_bounds(void const *first_body, void const *reference_body, void const *input,
	s_havok_relative_bounds *bounds);

/* Bound the first shape at its current placement. */
void __cdecl havok_compute_relative_bounds(void const *first_body, void const *reference_body, void const *input,
	s_havok_relative_bounds *bounds);

#endif
