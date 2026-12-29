// @flags /O2 /GL-
// A point on a rigid body moves with the center of mass plus a contribution from rotation.
// The latter is the cross product of angular velocity and the point's offset from the center.
#include "motion_dispatch.h"
#include "physlib_joint_solver.h"
#include <xmmintrin.h>

// @retail 0x3198b0
void c_motion_dispatch::velocity_at(__m128 const *point, __m128 *out) const
{
	__m128 const offset = _mm_sub_ps(*point, mass_centre);
	__m128 const angular = angular_velocity;
	*out = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(angular, angular, k_joint_shuffle_yzx),
			_mm_shuffle_ps(offset, offset, k_joint_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(angular, angular, k_joint_shuffle_zxy),
			_mm_shuffle_ps(offset, offset, k_joint_shuffle_yzx)));
	*out = _mm_add_ps(*out, linear_velocity);
}
