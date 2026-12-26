// @flags /O2 /GL-
// The ragdoll solver keeps the two pivots together and limits swing and twist in world space.
// Swing tilts the twist axes of the two bodies apart. Twist turns one body against the other around those axes.

#include "havok_joint_solver.h"
#include <math.h>

// Float epsilon, 2^-23. A cross product with a smaller squared length comes from two axes that are nearly parallel.
#define k_minimum_swing_axis_length_squared 1.1920928955078125e-7f
// No cosine reaches this, so the cone has no upper limit.
#define k_unreachable_cosine 100.0f

static __forceinline __m128 scale_joint_axis(float factor, __m128 const &axis)
{
	__m128 scalar = _mm_set_ss(factor);
	return _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, 0), axis);
}

// Adds the ragdoll joint's cone and plane limits on swing to the solver. The two twist axes give the cone
// cosine, which has only a lower limit. A's twist axis and B's plane axis give the plane sine.
// The solver skips a limit when the cross product is too small to give a stable rotation axis.
// @retail 0x312e00
void c_havok_ragdoll::build_swing_limits(__m128 const &twist, __m128 const &cone, __m128 const &plane,
	s_havok_solver_input const *input, s_havok_solver_output *output) const
{
	{
		__m128 axis = joint_cross(twist, cone);
		float axis_length_squared;
		_mm_store_ss(&axis_length_squared, joint_sum_three(_mm_mul_ps(axis, axis)));
		if (!(axis_length_squared < k_minimum_swing_axis_length_squared))
		{
			s_havok_angular_limit_input range;
			float error;
			_mm_store_ss(&error, joint_sum_three(_mm_mul_ps(twist, cone)));
			range.axis = scale_joint_axis(1.0f / sqrtf(axis_length_squared), axis);
			range.error = error;
			range.minimum = cone_limit;
			range.maximum = k_unreachable_cosine;
			havok_solver_add_angular_limits(&range, (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
		}
	}
	{
		__m128 axis = joint_cross(twist, plane);
		float axis_length_squared;
		_mm_store_ss(&axis_length_squared, joint_sum_three(_mm_mul_ps(axis, axis)));
		if (!(axis_length_squared < k_minimum_swing_axis_length_squared))
		{
			s_havok_angular_limit_input range;
			float error;
			_mm_store_ss(&error, joint_sum_three(_mm_mul_ps(twist, plane)));
			range.axis = scale_joint_axis(1.0f / sqrtf(axis_length_squared), axis);
			range.error = error;
			range.minimum = plane_low;
			range.maximum = plane_high;
			havok_solver_add_angular_limits(&range, (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
		}
	}
}

// Writes the solver rows of the whole joint: the swing limits, the twist limit, the rows that hold the pivots together
// and, with positive friction, one row along each axis of body A.
// Twist is the turn from B's plane axis to A's around the bisector of their world twist axes.
// The friction rows read their results from the last step after the first six, the places of the three limits and the
// three pivot rows. They do so even when a skipped swing limit moves the results one place forward.
// @retail 0x312fe0
void c_havok_ragdoll::build(s_havok_solver_input const *input, s_havok_solver_output *output)
{
	havok_solver_begin_joint((s_havok_joint_solver_pair const *)input, (s_havok_joint_operation_cursors *)output, (long)results, k_havok_solver_result_stride);
	s_havok_joint_body_view const *a = (s_havok_joint_body_view const *)body_a;
	// The joint stores each body's pivot, plane axis and twist axis consecutively. Only the pivot needs translation.
	__m128 world_a[3], world_b[3];
	rotate_joint_vectors(world_a, &pivot_a, a->transform(), 3);
	world_a[0] = _mm_add_ps(world_a[0], a->transform()->translation);
	rotate_joint_vectors(world_b, &pivot_b, ((s_havok_joint_body_view const *)body_b)->transform(), 3);
	world_b[0] = _mm_add_ps(world_b[0], ((s_havok_joint_body_view const *)body_b)->transform()->translation);

	build_swing_limits(world_a[2], world_b[2], world_b[1], input, output);

	// Project B's plane axis onto the plane perpendicular to the twist bisector.
	{
		s_havok_angular_limit_input range;
		range.axis = world_a[2]; // Replaced by the bisector below before anything reads it.
		__m128 axis = joint_normalize(_mm_add_ps(world_b[2], world_a[2]));
		__m128 perpendicular = joint_cross(axis, world_b[1]);
		__m128 reference = joint_cross(perpendicular, axis);
		__m128 &along = reference;
		range.minimum = twist_low;
		range.maximum = twist_high;
		float sine = joint_dot(perpendicular, world_a[1]);
		float cosine = joint_dot(along, world_a[1]);
		range.error = havok_approximate_atan2(sine, cosine);
		range.axis = axis;
		havok_solver_add_angular_limits(&range, (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
	}

	havok_solver_constrain_world_pivots(&world_a[0], &world_b[0],
		(s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);

	if (friction > 0.0f)
	{
		s_havok_angular_friction_input friction_rows;
		friction_rows.friction_limit = friction;
		friction_rows.axes = a->transform()->rotation;
		friction_rows.count = k_friction_row_count;
		friction_rows.values = (s_havok_friction_axis_result const *)&results[k_frictionless_result_count];
		havok_solver_add_angular_friction(&friction_rows,
			(s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
	}
}
