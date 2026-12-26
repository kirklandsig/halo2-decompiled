// @flags /O2 /GL-
// The ragdoll solver keeps the two pivots together and limits swing and twist in world space.

#include "havok_joint_solver.h"
#include <math.h>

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
		if (!(axis_length_squared < 1.1920928955078125e-7f))
		{
			s_havok_angular_limit_input range;
			float error;
			_mm_store_ss(&error, joint_sum_three(_mm_mul_ps(twist, cone)));
			range.axis = scale_joint_axis(1.0f / sqrtf(axis_length_squared), axis);
			range.error = error;
			range.minimum = cone_limit;
			range.maximum = 100.0f;
			havok_solver_add_angular_limits(&range, (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
		}
	}
	{
		__m128 axis = joint_cross(twist, plane);
		float axis_length_squared;
		_mm_store_ss(&axis_length_squared, joint_sum_three(_mm_mul_ps(axis, axis)));
		if (!(axis_length_squared < 1.1920928955078125e-7f))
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

// Measure the turn from B's plane axis to A's around the bisector of their world twist axes.
// Positive friction acts along all three axes of body A.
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
		range.axis = world_a[2];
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
		friction_rows.count = 3;
		friction_rows.values = (s_havok_friction_axis_result const *)&results[6];
		havok_solver_add_angular_friction(&friction_rows,
			(s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
	}
}
