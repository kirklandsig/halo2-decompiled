// @flags /O2 /GL- /GX
// The factories create hinge and ragdoll joints from supplied descriptions.
// The initialization callbacks construct the descriptions in supplied storage with zero axes.
// The caller must supply joint axes before validation can succeed.
#include "physlib_joint_descriptions.h"
#include <new>
#include "layout_checks.h"
#include "physlib_joint_description_factories.h"

CHECK_SIZE(s_physlib_hinge_defaults, 0x60);
CHECK_SIZE(s_physlib_limited_hinge_defaults, 0x90);
CHECK_SIZE(s_physlib_ragdoll_defaults, 0x90);
CHECK_OFFSET(s_physlib_ragdoll_defaults, cone_limit, 0x70);

#define k_default_ragdoll_plane_sine 0.025f
#define k_default_ragdoll_twist_radians 0.5236f
#define k_pi 3.1415927f

// Initialize a ragdoll description with zero pivots, zero axes and no friction.
// The cone allows no swing. Its limit is 1, the cosine of zero.
// The sine of the angle from B's plane to A's twist axis ranges from -0.025 to +0.025.
// Twist allows about 30 degrees in either direction.
// @retail 0x312920
s_physlib_ragdoll_defaults::s_physlib_ragdoll_defaults()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	plane_axis_a = _mm_setzero_ps();
	plane_axis_b = _mm_setzero_ps();
	twist_axis_a = _mm_setzero_ps();
	twist_axis_b = _mm_setzero_ps();
	cone_limit = 1.0f;
	plane_low = -k_default_ragdoll_plane_sine;
	plane_high = k_default_ragdoll_plane_sine;
	twist_low = -k_default_ragdoll_twist_radians;
	twist_high = k_default_ragdoll_twist_radians;
	friction = 0.0f;
}

// @retail 0x313320
s_physlib_limited_hinge_defaults::s_physlib_limited_hinge_defaults()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	axle_a = _mm_setzero_ps();
	axle_b = _mm_setzero_ps();
	perpendicular_a = _mm_setzero_ps();
	reference_a = _mm_setzero_ps();
	reference_b = _mm_setzero_ps();
	angle_min = -k_pi;
	angle_max = k_pi;
	friction = 0.0f;
}

// @retail 0x313b30
s_physlib_hinge_defaults::s_physlib_hinge_defaults()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	axle_b = _mm_setzero_ps();
	first_perpendicular_a = _mm_setzero_ps();
	second_perpendicular_a = _mm_setzero_ps();
}

// @retail 0x3129e0
void __cdecl physlib_ragdoll_description_initialize(void *storage)
{
	new (storage) s_physlib_ragdoll_defaults;
}

// Construct a limited hinge description in the supplied storage.
// It allows a full turn, from minus pi to pi radians, with no friction.
// @retail 0x3133d0
void __cdecl physlib_limited_hinge_description_initialize(void *storage)
{
	new (storage) s_physlib_limited_hinge_defaults;
}

// @retail 0x313bc0
void __cdecl physlib_hinge_description_initialize(void *storage)
{
	new (storage) s_physlib_hinge_defaults;
}

// @retail 0x312980
c_physlib_ragdoll *__cdecl physlib_ragdoll_create(s_physlib_ragdoll_description const *description)
{
	return new c_physlib_ragdoll(description);
}

// @retail 0x313370
c_physlib_limited_hinge *__cdecl physlib_limited_hinge_create(s_physlib_limited_hinge_description const *description)
{
	return new c_physlib_limited_hinge(description);
}

// @retail 0x313b60
c_physlib_hinge *__cdecl physlib_hinge_create(s_physlib_hinge_description const *description)
{
	return new c_physlib_hinge(description);
}
