// @flags /O2 /GL-
// The physics library checks joint axes and limits. Squared lengths must differ from 1 by less than 0.00001.
// For pairs of axes checked for perpendicularity, the absolute dot product must be below 0.00001.
// Only the ragdoll check rejects reversed limits.
#include "physlib_constraint_types.h"
#include <math.h>

#define k_axis_tolerance 1.0e-5f
#define k_two_pi 6.2831855f

// Returns the dot product of the two directions, ignoring their fourth components.
static __forceinline float physlib_dot3(__m128 first, __m128 second)
{
	__m128 product = _mm_mul_ps(first, second);
	__m128 y = _mm_shuffle_ps(product, product, k_physlib_splat_y);
	__m128 z = _mm_shuffle_ps(product, product, k_physlib_splat_z);
	y = _mm_add_ss(y, product);
	z = _mm_add_ss(z, y);
	float dot;
	_mm_store_ss(&dot, z);
	return dot;
}

// Returns true if all four axes have unit length, the cone cosine is in [-1, 1]
// and neither the plane limits nor the twist limits are reversed.
// @retail 0x312bf0
s_physlib_bool_result c_physlib_ragdoll::valid() const
{
	if (!(fabs(physlib_dot3(plane_axis_a, plane_axis_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(plane_axis_b, plane_axis_b) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(twist_axis_a, twist_axis_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(twist_axis_b, twist_axis_b) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (fabs(cone_limit) > 1.0f)
	{
		return false;
	}
	if (plane_low > plane_high)
	{
		return false;
	}
	if (twist_low > twist_high)
	{
		return false;
	}
	return true;
}

// Returns true if the two directions on A are perpendicular and both directions
// and the axle on B have unit length.
// @retail 0x313cc0
s_physlib_bool_result c_physlib_hinge::valid() const
{
	if (!(fabs(fabs(physlib_dot3(first_perpendicular_a, second_perpendicular_a))) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(first_perpendicular_a, first_perpendicular_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(second_perpendicular_a, second_perpendicular_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(axle_b, axle_b) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	return true;
}

// Returns true if the axes pass the length and perpendicularity checks and the maximum angle
// is at most one turn above the minimum. A negative range passes.
// Both axles, perpendicular_a and reference_a must have unit length. perpendicular_a must be perpendicular
// to reference_a. reference_b must be perpendicular to axle_b but its length is unchecked.
// @retail 0x3135f0
s_physlib_bool_result c_physlib_limited_hinge::valid() const
{
	if (!(fabs(fabs(physlib_dot3(perpendicular_a, reference_a))) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(fabs(physlib_dot3(reference_b, axle_b))) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(perpendicular_a, perpendicular_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(reference_a, reference_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(axle_b, axle_b) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	if (!(fabs(physlib_dot3(axle_a, axle_a) - 1.0f) < k_axis_tolerance))
	{
		return false;
	}
	float range;
	if (angle_min <= 0.0f && angle_max <= 0.0f)
	{
		range = (float)fabs(angle_min) + angle_max;
	}
	else
	{
		range = angle_max - angle_min;
	}
	if (range > k_two_pi)
	{
		return false;
	}
	return true;
}
