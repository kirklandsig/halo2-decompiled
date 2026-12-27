// @flags /O2 /GL-
// Havok (third-party physics library) builds a capsule on the heap from two endpoints and a radius.
#include "havok_allocated_capsule.h"
#include "havok_shape_method_bodies.h"

// Copies the description's user value, radius and two end points. The fourth term of each end point also
// holds the radius.
// @retail 0x2de750
c_havok_allocated_capsule::c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info) : c_havok_rounded_shape_base(info)
{
	first = info.first;
	first.m128_f32[3] = info.radius;
	second = info.second;
	second.m128_f32[3] = info.radius;
}

// The PC version uses the collision queries of the capsule stored in tag data.
DEFINE_HAVOK_CAPSULE_METHODS(c_havok_allocated_capsule, first, second)
