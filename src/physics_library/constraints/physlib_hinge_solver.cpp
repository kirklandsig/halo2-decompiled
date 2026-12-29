// @flags /O2 /GL-
// The hinge solver keeps the two pivots together and aligns the axles while allowing rotation
// around the hinge axis.

#include "physlib_joint_solver.h"

// These indices follow the joint's field order. Body A's three vectors start at pivot_a
// and body B's two start at pivot_b.
enum
{
	_hinge_vector_pivot = 0,
	_hinge_body_a_first_perpendicular = 1,
	_hinge_body_a_second_perpendicular = 2,
	_hinge_body_b_axle = 1,
	k_hinge_body_a_vector_count = 3,
	k_hinge_body_b_vector_count = 2
};

// Rotates the hinge vectors into world space and writes five solver rows to output.
// Two keep body B's axle perpendicular to both of body A's directions.
// Three hold the pivots together.
// @retail 0x313ef0
void c_physlib_hinge::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	// Each solver result occupies eight bytes, one float for the impulse and one for the remaining error.
	physlib_solver_begin_joint((s_physlib_joint_solver_pair const *)input,
		(s_physlib_joint_operation_cursors *)output, (long)results, k_physlib_solver_result_stride);
	s_physlib_joint_body_view const *first_body = (s_physlib_joint_body_view const *)body_a;
	s_physlib_joint_body_view const *second_body = (s_physlib_joint_body_view const *)body_b;
	__m128 world_a[k_hinge_body_a_vector_count];
	__m128 world_b[k_hinge_body_b_vector_count];
	rotate_joint_vectors(world_a, &pivot_a, first_body->transform(), k_hinge_body_a_vector_count);
	world_a[_hinge_vector_pivot] = _mm_add_ps(world_a[_hinge_vector_pivot], first_body->transform()->translation);
	rotate_joint_vectors(world_b, &pivot_b, second_body->transform(), k_hinge_body_b_vector_count);
	world_b[_hinge_vector_pivot] = _mm_add_ps(world_b[_hinge_vector_pivot], second_body->transform()->translation);
	{
		s_physlib_angular_alignment_input angular;
		angular.axis = world_a[_hinge_body_a_first_perpendicular];
		angular.direction_a = world_a[_hinge_body_a_second_perpendicular];
		angular.direction_b = world_b[_hinge_body_b_axle];
		physlib_solver_add_angular_correction(&angular,
			(s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);

		// Swapping A's directions reverses the sense of the turn. Reverse B's axle
		// to give the second correction the right sign.
		angular.axis = world_a[_hinge_body_a_second_perpendicular];
		angular.direction_a = world_a[_hinge_body_a_first_perpendicular];
		angular.direction_b = _mm_xor_ps(world_b[_hinge_body_b_axle], *(__m128 const *)joint_sign_bits);
		physlib_solver_add_angular_correction(&angular,
			(s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
	}
	physlib_solver_constrain_world_pivots(&world_a[_hinge_vector_pivot], &world_b[_hinge_vector_pivot],
		(s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
}
