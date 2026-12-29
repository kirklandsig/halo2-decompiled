/* Finds the axis-aligned bounds of a box that is turned and moved by a transform. */

#ifndef PHYSLIB_BOX_TRANSFORMED_BOUNDS_H
#define PHYSLIB_BOX_TRANSFORMED_BOUNDS_H

#include <xmmintrin.h>

/* Writes the lower and upper world corners, adding tolerance on each side. The transform gives
   three rotation columns followed by the center. The caller includes the rounding radius in tolerance. */
void __cdecl physlib_box_compute_transformed_bounds(
	void const *box_transform, const __m128 *half_extents, float tolerance, void *out);

#endif
