// @flags /O2 /GL-
// A temporary capsule serves one contact test, such as whether a crouching biped has room to stand.
// It starts with one reference and stores its radius in the fourth component of both endpoints.

#include "counted_reference_objects.h"
#include "physlib_shape_method_bodies.h"

// Copies the two endpoints and puts the radius into the fourth component of each.
// @retail 0x2de0a0
c_physlib_temporary_capsule::c_physlib_temporary_capsule(void const *first, void const *second, real radius)
{
	this->radius = radius;
	first_point = *(__m128 const *)first;
	second_point = *(__m128 const *)second;
	/* The index stays in a local to match the original's code. */
	long index = k_physlib_matrix_lane_count - 1;
	first_point.m128_f32[index] = radius;
	second_point.m128_f32[index] = radius;
}

// The PC version uses the collision queries of the capsule stored in tag data.
DEFINE_PHYSLIB_TEMPORARY_CAPSULE_METHODS(c_physlib_temporary_capsule, first_point, second_point)
