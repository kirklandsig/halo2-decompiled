// @flags /O2 /GL-
// The ball and socket constraint and the spring constraint write their rows for the constraint solver. A row stands for
// one direction of force or torque between the two bodies. Each has an eight-byte result, the stride passed to
// physlib_solver_begin_joint.
// Each solver helper sees just the fields it uses in the same input and output buffers.
#include "physlib_constraint_builders.h"

// Writes three rows, one for each world axis, that hold the pivots of the two bodies together.
// @retail 0x314220
void c_physlib_ball_socket::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	physlib_solver_begin_joint((s_physlib_joint_solver_pair const *)input, (s_physlib_joint_operation_cursors *)output, (long)results, k_physlib_solver_result_stride);
	physlib_solver_constrain_local_pivots(
		(s_physlib_joint_body_transform const *)physlib_constraint_get_body_transform(body_a),
		(s_physlib_joint_body_transform const *)physlib_constraint_get_body_transform(body_b),
		&pivot_a, &pivot_b, (s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
}

// Writes one row, along the line between the two pivots, that holds them `rest_length` apart. The distance comes
// from the processor's estimate of an inverse square root, refined once. The solver stores the target length
// minus the measured distance, multiplied by s_physlib_constraint_row_input::inverse_substep_time, one
// divided by the time of one solver iteration. It turns the distance into the speed that covers it.
// @retail 0x3149e0
void c_physlib_spring::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	physlib_solver_begin_joint((s_physlib_joint_solver_pair const *)input, (s_physlib_joint_operation_cursors *)output, (long)results, k_physlib_solver_result_stride);
	void *second_body = body_b;
	s_physlib_linear_axis_input row;
	// The transform writes each world pivot directly into its four-component row field.
	((c_transformed_point *)&row.point_a)->transform(physlib_constraint_get_body_transform(body_a), &pivot_a);
	((c_transformed_point *)&row.point_b)->transform(physlib_constraint_get_body_transform(second_body), &pivot_b);
	__m128 delta = _mm_sub_ps(row.point_a, row.point_b);
	__m128 squared = _mm_mul_ps(delta, delta);
	__m128 sum_xy_squared = _mm_shuffle_ps(squared, squared, k_physlib_splat_y);
	sum_xy_squared = _mm_add_ss(sum_xy_squared, squared);
	__m128 z_squared = _mm_shuffle_ps(squared, squared, k_physlib_splat_z);
	__m128 distance_squared = _mm_add_ss(z_squared, sum_xy_squared);
	// The low lane refines the estimate r to r * (3 - distance_squared * r * r) / 2.
	__m128 inverse_distance = _mm_rsqrt_ss(distance_squared);
	__m128 correction = _mm_mul_ss(_mm_mul_ss(distance_squared, inverse_distance), inverse_distance);
	correction = _mm_sub_ss(_mm_set_ss(3.0f), correction);
	inverse_distance = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_distance), correction);
	inverse_distance = _mm_shuffle_ps(inverse_distance, inverse_distance, k_physlib_splat_x);
	float distance;
	_mm_store_ss(&distance, _mm_mul_ss(distance_squared, inverse_distance));
	row.axis = _mm_mul_ps(inverse_distance, delta);
	physlib_solver_add_linear_correction(&row, (s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
	// The cursor has advanced one row. Replace that row's projected separation with the spring error.
	physlib_solver_set_spring_error(rest_length - distance, (__m128 const *)input, (s_physlib_joint_operation_cursors const *)output, 1);
}
