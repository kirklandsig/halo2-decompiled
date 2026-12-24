// @flags /O2 /GL-
// Havok (third-party physics library): the child shape's constructor from
// its description.
#include "child_shape_2dbfc0.h"

// Wraps a child shape and extends its bounds along the motion of the owning body.
// @retail 0x2dbf10
c_havok_swept_shape::c_havok_swept_shape(s_havok_swept_shape_description const &info)
	: c_havok_sweep_radius_base(info), child(info.child)
{
	sweep_offset = _mm_setzero_ps();
	child->reference_count++;
	owner_body = 0;
	distance_squared = info.distance * info.distance;
	distance = info.distance;
	float second = info.second_distance;
	second_distance = second;
	float gap = distance - second;
	shortfall_squared = gap * gap;
	radius = child->radius;
}
