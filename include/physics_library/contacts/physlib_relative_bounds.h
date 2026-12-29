/* Bound the first shape in the reference body's frame, allowing for the query tolerance.
   Both bodies have the layout of s_physlib_child_query_body in physlib_wrapped_shape_queries.h.
   input starts with the fields of s_physlib_contact_query_input in physlib_query_transform.h.
   physlib_compute_swept_bounds also needs the first body's full displacement in world space
   at offset 0x10, as in s_physlib_swapped_cast_query in physlib_reversed_cast.h. */

#ifndef PHYSLIB_RELATIVE_BOUNDS_H
#define PHYSLIB_RELATIVE_BOUNDS_H

#include <xmmintrin.h>

/* The tree query uses these corners to select candidate children. */
struct s_physlib_relative_bounds
{
	__m128 minimum;
	__m128 maximum;
};

/* Gives the box of the first shape over its whole path in the reference body's frame. The full displacement
   from input is rotated into that frame, and the box extends on each axis in the direction of travel
   to include both ends of the path. */
void __cdecl physlib_compute_swept_bounds(void const *first_body, void const *reference_body, void const *input,
	s_physlib_relative_bounds *bounds);

/* Bound the first shape at its current placement. */
void __cdecl physlib_compute_relative_bounds(void const *first_body, void const *reference_body, void const *input,
	s_physlib_relative_bounds *bounds);

#endif
