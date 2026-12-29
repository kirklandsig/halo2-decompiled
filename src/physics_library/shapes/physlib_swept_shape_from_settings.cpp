// @flags /O2 /GL-
// A swept shape built from settings starts without an owning body or a sweep offset.
// It holds a reference to the child and uses the child's radius even if the settings specify another.
#include "physlib_swept_shape.h"

// @retail 0x2dbf10
c_physlib_swept_shape::c_physlib_swept_shape(s_physlib_swept_shape_description const &info)
	: c_physlib_typed_rounded_shape_base(info), child(info.child)
{
	sweep_offset = _mm_setzero_ps();
	child->reference_count++;
	owner_body = 0;
	speed_threshold_squared = info.speed_threshold * info.speed_threshold;
	speed_threshold = info.speed_threshold;
	float reduction = info.speed_reduction;
	speed_reduction = reduction;
	float reduced_threshold = speed_threshold - reduction;
	reduced_speed_threshold_squared = reduced_threshold * reduced_threshold;
	radius = child->radius;
}
