// @flags /O2 /GL-
// The physics library builds a capsule on the heap from two endpoints and a radius.
#include "physlib_allocated_capsule.h"
#include "physlib_shape_method_bodies.h"

// Copies the description's user value, radius and two end points. The fourth term of each end point also
// holds the radius.
// @retail 0x2de750
c_physlib_allocated_capsule::c_physlib_allocated_capsule(s_physlib_rounded_primitive_settings const &info) : c_physlib_rounded_shape_base(info)
{
	first = info.first;
	first.m128_f32[3] = info.radius;
	second = info.second;
	second.m128_f32[3] = info.radius;
}

// The PC version uses the collision queries of the capsule stored in tag data.
DEFINE_PHYSLIB_CAPSULE_METHODS(c_physlib_allocated_capsule, first, second)
