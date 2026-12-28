// @flags /O2 /GL-
// The limited hinge solver keeps the pivots together and the axles aligned.
// It enforces angle limits and applies optional friction around the hinge axis.
#include "havok_joint_solver.h"

enum
{
	k_body_a_vector_count = 4,
	k_body_b_vector_count = 3,
	k_friction_result_index = 6
};

#define k_pi 3.1415927f
#define k_two_pi 6.2831855f

// Writes the solver rows that align the axles, limit the angle and hold the pivots together.
// The seven result slots cover two alignment rows, one angle limit, three pivot rows and friction.
// The friction slot is always there, but its row is written only when friction is nonzero.
// @retail 0x313810
void c_havok_limited_hinge::build(s_havok_solver_input const *input, s_havok_solver_output *output)
{
	havok_solver_begin_joint((s_havok_joint_solver_pair const *)input,
		(s_havok_joint_operation_cursors *)output, (long)results, k_havok_solver_result_stride);
	s_havok_joint_body_view const *first_body = (s_havok_joint_body_view const *)body_a;
	// The volatile reference preserves the original second read of body_b after rotation.
	void * const volatile &second_body = body_b;

	// The vectors follow the joint's field order. A has pivot, axle, perpendicular and reference.
	// B has pivot, axle and reference. Only the pivots need translation.
	__m128 world_a[k_body_a_vector_count];
	__m128 world_b[k_body_b_vector_count];
	rotate_joint_vectors(world_a, &pivot_a, first_body->transform(), k_body_a_vector_count);
	world_a[0] = _mm_add_ps(world_a[0], first_body->transform()->translation);
	rotate_joint_vectors(world_b, &pivot_b, ((s_havok_joint_body_view const *)second_body)->transform(), k_body_b_vector_count);
	world_b[0] = _mm_add_ps(world_b[0], ((s_havok_joint_body_view const *)second_body)->transform()->translation);
	{
		s_havok_angular_alignment_input angular;
		angular.axis = world_a[2];
		angular.error_a = world_a[3];
		angular.error_b = world_b[1];
		havok_solver_add_angular_correction(&angular, (s_havok_constraint_row_input const *)input,
			(s_havok_solver_output_cursors *)output);
		angular.axis = world_a[3];
		angular.error_a = world_a[2];
		angular.error_b = _mm_xor_ps(world_b[1], *(__m128 const *)joint_sign_bits);
		havok_solver_add_angular_correction(&angular, (s_havok_constraint_row_input const *)input,
			(s_havok_solver_output_cursors *)output);
	}
	{
		s_havok_angular_limit_input range;
		range.axis = world_a[1];
		range.minimum = angle_min;
		range.maximum = angle_max;
		// Measure the angle between the two reference directions around the hinge axle.
		float sine = joint_dot(world_b[2], world_a[2]);
		float cosine = joint_dot(joint_cross(world_b[2], world_b[1]), world_a[2]);
		range.error = havok_approximate_atan2(sine, cosine);
		// Adding or subtracting a full turn keeps the angle continuous at plus or minus pi radians.
		if (previous_angle - range.error > k_pi)
		{
			range.error += k_two_pi;
		}
		else if (range.error - previous_angle > k_pi)
		{
			range.error -= k_two_pi;
		}
		previous_angle = range.error;
		havok_solver_add_angular_limits(&range, (s_havok_constraint_row_input const *)input,
			(s_havok_solver_output_cursors *)output);
	}

	havok_solver_constrain_world_pivots(&world_a[0], &world_b[0],
		(s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);

	if (friction != 0.0f)
	{
		s_havok_angular_friction_input friction_rows;
		friction_rows.axes = &world_a[1];
		friction_rows.friction_limit = friction;
		friction_rows.count = 1;
		friction_rows.axis_results = (s_havok_friction_axis_result const *)&results[k_friction_result_index];
		havok_solver_add_angular_friction(&friction_rows, (s_havok_constraint_row_input const *)input,
			(s_havok_solver_output_cursors *)output);
	}
}
