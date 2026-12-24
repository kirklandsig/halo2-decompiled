// @flags /O2 /GL-
// A swept shape built from settings starts without an owning body or a sweep offset.
// It holds a reference to the child and uses the child's radius even if the settings specify another.
#include "havok_swept_shape.h"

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
