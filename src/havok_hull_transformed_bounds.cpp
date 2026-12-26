// @flags /O2 /GL-
// The hull uses its local bounding box to compute transformed bounds. The hull radius and
// the collision tolerance both expand the resulting box.
#include "convex_hull_shape.h"
#include "havok_box_bounds.h"

// @retail 0x2fd8a0
void c_shape_array_members::get_bounds(const __m128 *matrix, float tolerance, __m128 *output) const
{
	havok_box_compute_bounds(matrix, &half_extents, &centre, tolerance + radius, output);
}
