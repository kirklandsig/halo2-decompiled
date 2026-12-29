// @flags /O2 /GL-
// A shape list combines its children's transformed bounding boxes into one box.
#include <xmmintrin.h>

#include "shape_child_list.h"

// Writes one box around all the transformed child boxes, each grown by tolerance.
// The list must contain at least one child because its box supplies the initial bounds.
// @retail 0x2fc120
void c_physlib_shape_list::get_bounds(__m128 const *transform, float tolerance, s_physlib_shape_list_bounds *out) const
{
	children[0].shape->box_around(transform, tolerance, out);
	for (long i = 1; i < count; i++)
	{
		s_physlib_shape_list_bounds child;
		children[i].shape->box_around(transform, tolerance, &child);
		out->minimum = _mm_min_ps(out->minimum, child.minimum);
		out->maximum = _mm_max_ps(out->maximum, child.maximum);
	}
}
