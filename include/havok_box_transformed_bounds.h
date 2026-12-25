/* Finds the axis-aligned bounds of a box that is turned and moved by a transform. */

#ifndef HAVOK_BOX_TRANSFORMED_BOUNDS_H
#define HAVOK_BOX_TRANSFORMED_BOUNDS_H

#include <xmmintrin.h>

/* query is the transform, and out receives the lower and the upper corner. */
void __cdecl havok_box_compute_transformed_bounds(
	void const *query, const __m128 *half_extents, float tolerance, void *out);

#endif
