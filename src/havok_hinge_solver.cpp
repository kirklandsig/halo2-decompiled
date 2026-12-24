// @flags /O2 /GL-
#include "joint_builders_312e00.h"

// @retail 0x313ef0
void c_havok_hinge::build(s_havok_solver_input const *input, s_havok_solver_output *output)
{
	havok_solver_begin_joint((s_havok_joint_solver_pair const *)input, (s_havok_joint_operation_cursors *)output, (long)results, 8);
	s_havok_joint_body_view const *a = (s_havok_joint_body_view const *)body_a;
	s_havok_joint_body_view const *b = (s_havok_joint_body_view const *)body_b;
	__m128 world_a[3], world_b[2];
	rotate_joint_vectors(world_a, &pivot_a, a->transform(), 3);
	world_a[0] = _mm_add_ps(world_a[0], a->transform()->translation);
	rotate_joint_vectors(world_b, &pivot_b, b->transform(), 2);
	world_b[0] = _mm_add_ps(world_b[0], b->transform()->translation);
	{
		s_havok_angular_alignment_input angular;
		angular.axis = world_a[1];
		angular.error_a = world_a[2];
		angular.error_b = world_b[1];
		havok_solver_add_angular_correction(&angular, (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
		angular.axis = world_a[2];
		angular.error_a = world_a[1];
		angular.error_b = _mm_xor_ps(world_b[1], *(__m128 const *)joint_sign_bits);
		havok_solver_add_angular_correction(&angular, (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
	}
	havok_solver_constrain_world_pivots(&world_a[0], &world_b[0], (s_havok_constraint_row_input const *)input, (s_havok_solver_output_cursors *)output);
}
