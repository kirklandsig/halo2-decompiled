/* The bounds of a box that is turned and moved by a transform. */

#ifndef PHYSLIB_BOX_BOUNDS_H
#define PHYSLIB_BOX_BOUNDS_H

#include "base_definitions.h"
#include <xmmintrin.h>

/* Compute the axis-aligned world bounds of a box from its local center and half extents.
   matrix holds three rotation columns followed by the translation. Expand each face by expansion.
   Write the lower world corner first and the upper corner second. */
void __cdecl physlib_box_compute_bounds(
	const __m128 *matrix, const __m128 *extent, const __m128 *center, real expansion, __m128 *output);

#endif
