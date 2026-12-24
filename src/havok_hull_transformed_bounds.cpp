// @flags /O2 /GL-
// Havok (third-party physics library): the bounds of a box under a transform,
// grown by the box's radius and a tolerance (through the game's havok_box_compute_bounds).
#include "convex_hull_shape.h"

void __cdecl havok_box_compute_bounds(const __m128 *matrix, const __m128 *extent,
	const __m128 *center, float expansion, __m128 *output);

// @retail 0x2fd8a0
void c_shape_array_members::get_bounds(const __m128 *matrix, float tolerance, __m128 *output) const
{
	havok_box_compute_bounds(matrix, &extent, &center, tolerance + radius, output);
}
