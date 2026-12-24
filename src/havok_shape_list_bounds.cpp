// @flags /O2 /GL-
// Havok (third-party physics library): a list of shapes' bounding box: the
// union of every child's box.
#include <xmmintrin.h>

#include "shape_child_list.h"

// @retail 0x2fc120
void c_havok_shape_list::get_bounds(__m128 const *transform, float tolerance, aabb_2fc120 *out) const
{
	children[0].shape->box_around(transform, tolerance, out);
	for (long i = 1; i < child_count; i++)
	{
		aabb_2fc120 child;
		children[i].shape->box_around(transform, tolerance, &child);
		out->minimum = _mm_min_ps(out->minimum, child.minimum);
		out->maximum = _mm_max_ps(out->maximum, child.maximum);
	}
}
