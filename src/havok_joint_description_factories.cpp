// @flags /O2 /GL- /GX
// The game fills in hinge and ragdoll snapshots before creating joints from them.
#include "havok_joint_descriptions.h"
#include <new>
#include "layout_checks.h"
#include "havok_joint_description_factories.h"

CHECK_SIZE(s_havok_hinge_defaults, 0x60);
CHECK_SIZE(s_havok_limited_hinge_defaults, 0x90);
CHECK_SIZE(s_havok_ragdoll_defaults, 0x90);
CHECK_OFFSET(s_havok_ragdoll_defaults, cone_limit, 0x70);

// Ragdoll limits are in radians. The default allows about 30 degrees of twist in either direction.
// @retail 0x312920
s_havok_ragdoll_defaults::s_havok_ragdoll_defaults()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	plane_axis_a = _mm_setzero_ps();
	plane_axis_b = _mm_setzero_ps();
	twist_axis_a = _mm_setzero_ps();
	twist_axis_b = _mm_setzero_ps();
	cone_limit = 1.0f;
	plane_low = -0.025f;
	plane_high = 0.025f;
	twist_low = -0.5236f;
	twist_high = 0.5236f;
	friction = 0.0f;
}

// @retail 0x313320
s_havok_limited_hinge_defaults::s_havok_limited_hinge_defaults()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	axle_a = _mm_setzero_ps();
	axle_b = _mm_setzero_ps();
	perp_a = _mm_setzero_ps();
	reference_a = _mm_setzero_ps();
	reference_b = _mm_setzero_ps();
	angle_min = -3.1415927410125732f;
	angle_max = 3.1415927410125732f;
	friction = 0.0f;
}

// @retail 0x313b30
s_havok_hinge_defaults::s_havok_hinge_defaults()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	axle_b = _mm_setzero_ps();
	axle_a = _mm_setzero_ps();
	perpendicular_a = _mm_setzero_ps();
}

// @retail 0x3129e0
void __cdecl havok_ragdoll_description_initialize(void *storage)
{
	new (storage) s_havok_ragdoll_defaults;
}

// A new limited hinge allows a full turn, from minus pi to pi radians, with no friction.
// @retail 0x3133d0
void __cdecl havok_limited_hinge_description_initialize(void *storage)
{
	new (storage) s_havok_limited_hinge_defaults;
}

// @retail 0x313bc0
void __cdecl havok_hinge_description_initialize(void *storage)
{
	new (storage) s_havok_hinge_defaults;
}

// @retail 0x312980
c_havok_ragdoll *__cdecl havok_ragdoll_create(s_havok_ragdoll_description const *description)
{
	return new c_havok_ragdoll(description);
}

// @retail 0x313370
c_havok_limited_hinge *__cdecl havok_limited_hinge_create(s_havok_limited_hinge_description const *description)
{
	return new c_havok_limited_hinge(description);
}

// @retail 0x313b60
c_havok_hinge *__cdecl havok_hinge_create(s_havok_hinge_description const *description)
{
	return new c_havok_hinge(description);
}
