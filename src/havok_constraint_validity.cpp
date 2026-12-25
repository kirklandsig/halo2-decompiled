// @flags /O2 /GL-
// Havok checks joint axes and limits. Squared lengths must differ from 1 by less than 0.00001.
// For pairs of axes checked for perpendicularity, the absolute dot product must be below 0.00001.
// Only the ragdoll check rejects reversed limits.
#include "havok_constraint_types.h"
#include <math.h>

static __forceinline float havok_dot3(__m128 a, __m128 b)
{
	__m128 product = _mm_mul_ps(a, b);
	__m128 y = _mm_shuffle_ps(product, product, 0x55);
	__m128 z = _mm_shuffle_ps(product, product, 0xaa);
	y = _mm_add_ss(y, product);
	z = _mm_add_ss(z, y);
	float value;
	_mm_store_ss(&value, z);
	return value;
}

// @retail 0x312bf0
s_havok_bool_result c_havok_ragdoll::valid() const
{
	if (!(fabs(havok_dot3(plane_axis_a, plane_axis_a) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(plane_axis_b, plane_axis_b) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(twist_axis_a, twist_axis_a) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(twist_axis_b, twist_axis_b) - 1.0f) < 1.0e-5f)) return false;
	if (fabs(cone_limit) > 1.0f) return false;
	if (plane_low > plane_high) return false;
	if (twist_low > twist_high) return false;
	return true;
}

// @retail 0x313cc0
s_havok_bool_result c_havok_hinge::valid() const
{
	if (!(fabs(fabs(havok_dot3(axle_a, perpendicular_a))) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(axle_a, axle_a) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(perpendicular_a, perpendicular_a) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(axle_b, axle_b) - 1.0f) < 1.0e-5f)) return false;
	return true;
}

// The hinge rejects a maximum more than one turn above the minimum. A negative range passes.
// @retail 0x3135f0
s_havok_bool_result c_havok_limited_hinge::valid() const
{
	if (!(fabs(fabs(havok_dot3(perp_a, reference_a))) < 1.0e-5f)) return false;
	if (!(fabs(fabs(havok_dot3(reference_b, axle_b))) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(perp_a, perp_a) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(reference_a, reference_a) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(axle_b, axle_b) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_dot3(axle_a, axle_a) - 1.0f) < 1.0e-5f)) return false;
	float range;
	if (angle_min <= 0.0f && angle_max <= 0.0f)
		range = (float)fabs(angle_min) + angle_max;
	else
		range = angle_max - angle_min;
	if (range > 6.28318548f) return false;
	return true;
}
