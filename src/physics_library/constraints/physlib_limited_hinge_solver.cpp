// @flags /O2 /GL-
// The limited hinge solver keeps the pivots together and the axles aligned.
// It enforces angle limits and applies optional friction around the hinge axis.
#include "physlib_joint_solver.h"

// The places of the vectors that build turns into world space, in the order of the joint's fields.
enum
{
	_limited_hinge_vector_pivot = 0,
	_limited_hinge_body_a_axle = 1,
	_limited_hinge_body_a_perpendicular = 2,
	_limited_hinge_body_a_reference = 3,
	k_limited_hinge_body_a_vector_count = 4,
	_limited_hinge_body_b_axle = 1,
	_limited_hinge_body_b_reference = 2,
	k_limited_hinge_body_b_vector_count = 3
};

#define k_pi 3.1415927f
#define k_two_pi 6.2831855f

// Writes the solver rows that align the axles, limit the angle, hold the pivots together and apply friction.
// The seven results lie in the same order. The friction result is always there, but its row is written only
// when friction is nonzero.
// @retail 0x313810
void c_physlib_limited_hinge::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	physlib_solver_begin_joint((s_physlib_joint_solver_pair const *)input,
		(s_physlib_joint_operation_cursors *)output, (long)results, k_physlib_solver_result_stride);
	s_physlib_joint_body_view const *first_body = (s_physlib_joint_body_view const *)body_a;
	// The volatile reference preserves the original second read of body_b after rotation.
	void * const volatile &second_body = body_b;

	// All vectors are rotated from the joint's fields. Only the pivots need translation too.
	__m128 world_a[k_limited_hinge_body_a_vector_count];
	__m128 world_b[k_limited_hinge_body_b_vector_count];
	rotate_joint_vectors(world_a, &pivot_a, first_body->transform(), k_limited_hinge_body_a_vector_count);
	world_a[_limited_hinge_vector_pivot] = _mm_add_ps(world_a[_limited_hinge_vector_pivot],
		first_body->transform()->translation);
	rotate_joint_vectors(world_b, &pivot_b, ((s_physlib_joint_body_view const *)second_body)->transform(),
		k_limited_hinge_body_b_vector_count);
	world_b[_limited_hinge_vector_pivot] = _mm_add_ps(world_b[_limited_hinge_vector_pivot],
		((s_physlib_joint_body_view const *)second_body)->transform()->translation);
	// Two corrections keep B's axle at right angles to A's perpendicular and reference, so the axles stay aligned.
	{
		s_physlib_angular_alignment_input angular;
		angular.axis = world_a[_limited_hinge_body_a_perpendicular];
		angular.direction_a = world_a[_limited_hinge_body_a_reference];
		angular.direction_b = world_b[_limited_hinge_body_b_axle];
		physlib_solver_add_angular_correction(&angular, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
		angular.axis = world_a[_limited_hinge_body_a_reference];
		angular.direction_a = world_a[_limited_hinge_body_a_perpendicular];
		angular.direction_b = _mm_xor_ps(world_b[_limited_hinge_body_b_axle], *(__m128 const *)joint_sign_bits);
		physlib_solver_add_angular_correction(&angular, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}
	{
		s_physlib_angular_limit_input range;
		range.axis = world_a[_limited_hinge_body_a_axle];
		range.minimum = angle_min;
		range.maximum = angle_max;
		// Measure the turn from B's reference to A's around the hinge axle.
		// Crossing B's reference with its axle gives B's perpendicular.
		// The dot product of the two perpendiculars gives the cosine when both have unit length.
		float sine = joint_dot(world_b[_limited_hinge_body_b_reference], world_a[_limited_hinge_body_a_perpendicular]);
		float cosine = joint_dot(joint_cross(world_b[_limited_hinge_body_b_reference], world_b[_limited_hinge_body_b_axle]),
			world_a[_limited_hinge_body_a_perpendicular]);
		range.measured = physlib_approximate_atan2(sine, cosine);
		// Adding or subtracting a full turn keeps the angle continuous at plus or minus pi radians.
		if (previous_angle - range.measured > k_pi)
		{
			range.measured += k_two_pi;
		}
		else if (range.measured - previous_angle > k_pi)
		{
			range.measured -= k_two_pi;
		}
		previous_angle = range.measured;
		physlib_solver_add_angular_limits(&range, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}

	physlib_solver_constrain_world_pivots(&world_a[_limited_hinge_vector_pivot], &world_b[_limited_hinge_vector_pivot],
		(s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);

	if (friction != 0.0f)
	{
		s_physlib_angular_friction_input friction_rows;
		friction_rows.axes = &world_a[_limited_hinge_body_a_axle];
		friction_rows.friction_limit = friction;
		friction_rows.count = 1;
		friction_rows.axis_results =
			(s_physlib_friction_axis_result const *)&results[c_physlib_limited_hinge::k_frictionless_result_count];
		physlib_solver_add_angular_friction(&friction_rows, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}
}
