/* The bounds of a box that is turned and moved by a transform. */

#ifndef HAVOK_BOX_BOUNDS_H
#define HAVOK_BOX_BOUNDS_H

#include "base_definitions.h"
#include <xmmintrin.h>

/* Finds the bounds of a box from its half extents and its center in the box's own frame, widened by the
   expansion. */
void __cdecl havok_box_compute_bounds(
	const __m128 *matrix, const __m128 *extent, const __m128 *center, real expansion, __m128 *output);

#endif
