// @flags /O2 /GL-
// The builders that turn the joints and contacts of two bodies into Jacobian rows for the constraint solver. Each row
// describes how the two bodies respond to an impulse along one axis.
// The builders also write a separate stream of operations, which tells the solver how to use the rows.
// The cursors point to the next free row vector and operation word.
// The identity transform supplies the three world axes.
// For joints, start at physlib_solver_add_linear_correction. For contacts, start at physlib_contact_build, at the end.
// An opcode is the first word of an operation. physlib_solver_rows.h tells what it packs and has the values.
#include "physlib_shuffle_orders.h"
#include "physlib_collection_queries.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_contact_constraint_sizes.h"
#include "physlib_solver_rows.h"
#include "physlib_contact_row_builder.h"
#include "layout_checks.h"
#include "float_rounding.h"
#include <math.h>

// A row's diagonal is the change in relative velocity along its axis per unit impulse.
// This small value is added to every diagonal, so that two bodies that nothing can move still give a finite reciprocal.
#define k_physlib_solver_diagonal_epsilon 1.1920928955078125e-7f

// The fourth lane holds a scalar alongside the three coordinates of a vector.
// A linear row stores its diagonal until a paired solve replaces it with the row's own factor.
#define k_physlib_row_diagonal_lane 3
#define k_physlib_body_inverse_mass_lane 3

// Flipping the sign bits reverses an axis for the second body.
__declspec(align(16)) static unsigned long const solver_sign_bits[k_physlib_matrix_lane_count] =
	{k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask};

// Turns a world direction into the coordinates of the body's angular velocity, using the body's stored axes.
// Fixed bodies give zero.
static inline __m128 rotated_axis(__m128 const &axis, s_physlib_jacobian_body_input const *body)
{
	__m128 z = _mm_mul_ps(body->axes[2], _mm_shuffle_ps(axis, axis, k_shuffle_splat_z));
	__m128 y = _mm_mul_ps(body->axes[1], _mm_shuffle_ps(axis, axis, k_shuffle_splat_y));
	__m128 x = _mm_mul_ps(body->axes[0], _mm_shuffle_ps(axis, axis, k_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// Return the axis in the coordinates of the body's angular velocity.
static inline __m128 body_axis(__m128 const &axis, s_physlib_jacobian_body_input const *body)
{
	__m128 result = axis;
	if (!body->uses_world_angular_axes)
		result = rotated_axis(result, body);
	return result;
}

// Return the cross product of a and b, in that order.
// Crossing the lever arm with the impulse axis gives the turning effect of the impulse.
// The builders reverse the order for the opposite impulse on body B.
static inline __m128 cross_axis(__m128 const &a, __m128 const &b)
{
	__m128 reverse = _mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx));
	__m128 forward = _mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy));
	return _mm_sub_ps(forward, reverse);
}

// Adds x, y and z without the scalar in the fourth lane.
static inline float sum_three(__m128 const &value)
{
	__m128 xy = _mm_add_ss(_mm_shuffle_ps(value, value, k_shuffle_splat_y), value);
	__m128 xyz = _mm_add_ss(_mm_shuffle_ps(value, value, k_shuffle_splat_z), xy);
	float result;
	_mm_store_ss(&result, xyz);
	return result;
}

// Return the three terms whose sum gives the contribution of turning to the row's diagonal.
// The diagonal is the change in velocity along the row for an impulse of one.
// Its reciprocal is the row's mass.
static inline __m128 angular_diagonal_terms(__m128 const &a, __m128 const &b,
	s_physlib_jacobian_body_input const *body_a, s_physlib_jacobian_body_input const *body_b)
{
	__m128 b_squared = _mm_mul_ps(b, b);
	__m128 b_weighted = _mm_mul_ps(b_squared, body_b->inverse_inertia);
	__m128 a_squared = _mm_mul_ps(a, a);
	__m128 a_weighted = _mm_mul_ps(a_squared, body_a->inverse_inertia);
	return _mm_add_ps(a_weighted, b_weighted);
}

// Writes the axis to result in the coordinates of the body's angular velocity, as body_axis returns it.
// The builders use both forms and aligned loads to match the original's code.
static __forceinline void store_body_axis(__m128 &result, __m128 const &axis, s_physlib_jacobian_body_input const *body)
{
	if (body->uses_world_angular_axes)
		result = axis;
	else
		result = rotated_axis(axis, body);
}

// Adds one angular row that turns the bodies around the axis until the two directions stand at a right angle.
// Their dot product, which is zero there, sets the correction. The operation takes four bytes.
// @retail 0x31e7b0
void __cdecl physlib_solver_add_angular_correction(s_physlib_angular_alignment_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)output->terms;
	store_body_axis(row->a, input->axis, body_a);
	if (body_b->uses_world_angular_axes)
	{
		row->b = _mm_xor_ps(input->axis, *(__m128 const *)solver_sign_bits);
	}
	else
	{
		__m128 negative_axis = _mm_xor_ps(input->axis, *(__m128 const *)solver_sign_bits);
		__m128 row_angular_b = rotated_axis(negative_axis, body_b);
		row->b = row_angular_b;
	}
	row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / (sum_three(angular_diagonal_terms(row->a, row->b, body_a, body_b)) + k_physlib_solver_diagonal_epsilon);
	float error = -(input->direction_b.m128_f32[2] * input->direction_a.m128_f32[2]
		+ input->direction_b.m128_f32[1] * input->direction_a.m128_f32[1]
		+ input->direction_b.m128_f32[0] * input->direction_a.m128_f32[0]) * pair->inverse_substep_time;
	unsigned long *op = output->operations;
	*op = k_physlib_angular_correction_opcode;
	output->terms = (__m128 *)(row + 1);
	output->operations = op + 1;
	row->b.m128_f32[k_physlib_row_error_lane] = error;
}

// Adds one friction row per axis, each with its own error and the same impulse limit.
// @retail 0x31e900
void __cdecl physlib_solver_add_angular_friction(s_physlib_angular_friction_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	// The reference keeps the original access to the input pointer inside the loop.
	s_physlib_angular_friction_input const * const &input_ref = input;
	__m128 const *axis = input_ref->axes;
	s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)output->terms;
	s_physlib_friction_limit_operation *op = (s_physlib_friction_limit_operation *)output->operations;
	s_physlib_friction_axis_result const *value = input_ref->axis_results;
	for (long count = input_ref->count; --count >= 0; ++op, ++axis, ++row, ++value)
	{
		s_physlib_jacobian_body_input const *body_a = pair->a;
		s_physlib_jacobian_body_input const *body_b = pair->b;
		store_body_axis(row->a, *axis, body_a);
		if (body_b->uses_world_angular_axes)
		{
			row->b = _mm_xor_ps(*axis, *(__m128 const *)solver_sign_bits);
		}
		else
		{
			__m128 negative_axis = _mm_xor_ps(*axis, *(__m128 const *)solver_sign_bits);
			row->b = rotated_axis(negative_axis, body_b);
		}
		row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / (sum_three(angular_diagonal_terms(row->a, row->b, body_a, body_b)) + k_physlib_solver_diagonal_epsilon);
		float scaled_limit = pair->substep_time * input_ref->friction_limit;
		op->opcode = k_physlib_angular_friction_opcode;
		op->maximum = scaled_limit;
		row->b.m128_f32[k_physlib_row_error_lane] = value->error * pair->inverse_substep_time;
	}
	output->terms = (__m128 *)row;
	output->operations = (unsigned long *)op;
}

// Adds one row that limits rotation around the axis. The row uses half the usual mass. Its softness is the fraction
// of the error that one iteration corrects, here one half.
// The builder multiplies both limits and the measured value by the negative inverse_substep_time.
// @retail 0x31f000
void __cdecl physlib_solver_add_angular_limits(s_physlib_angular_limit_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)output->terms;
	s_physlib_angular_limit_operation *op = (s_physlib_angular_limit_operation *)output->operations;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	store_body_axis(row->a, input->axis, body_a);
	if (body_b->uses_world_angular_axes)
	{
		row->b = _mm_xor_ps(input->axis, *(__m128 const *)solver_sign_bits);
	}
	else
	{
		__m128 negative_axis = _mm_xor_ps(input->axis, *(__m128 const *)solver_sign_bits);
		__m128 row_angular_b = rotated_axis(negative_axis, body_b);
		row->b = row_angular_b;
	}
	row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / (sum_three(angular_diagonal_terms(row->a, row->b, body_a, body_b)) + k_physlib_solver_diagonal_epsilon);
	float scale = -pair->inverse_substep_time;
	float minimum = scale * input->minimum;
	float maximum = scale * input->maximum;
	op->opcode = k_physlib_angular_limits_opcode;
	op->minimum = minimum;
	op->maximum = maximum;
	op->softness = 0.5f;
	output->operations = (unsigned long *)(op + 1);
	output->terms = (__m128 *)(row + 1);
	row->b.m128_f32[k_physlib_row_error_lane] = scale * input->measured;
	row->a.m128_f32[k_physlib_row_mass_lane] *= 0.5f;
}

// Adds one row of friction, which resists sliding along the axis at a point that both bodies share.
// The row stores the diagonal and its reciprocal, and the operation stores the scaled friction limit.
// @retail 0x31ea90
void __cdecl physlib_solver_add_linear_friction(s_physlib_linear_friction_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)output->terms;
	row->linear = input->axis;
	__m128 relative_a = _mm_sub_ps(input->point, body_a->center);
	__m128 relative_b = _mm_sub_ps(input->point, body_b->center);
	__m128 angular_a = cross_axis(relative_a, input->axis);
	store_body_axis(row->a, angular_a, body_a);
	__m128 angular_b = cross_axis(input->axis, relative_b);
	__m128 row_angular_a;
	if (body_b->uses_world_angular_axes)
	{
		row_angular_a = _mm_load_ps((float const *)&row->a);
		row->b = angular_b;
	}
	else
	{
		__m128 row_angular_b;
		store_body_axis(row_angular_b, angular_b, body_b);
		row_angular_a = _mm_load_ps((float const *)&row->a);
		row->b = row_angular_b;
	}
	float diagonal = body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
		+ body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
		+ k_physlib_solver_diagonal_epsilon;
	float angular = sum_three(angular_diagonal_terms(row_angular_a, row->b, body_a, body_b));
	diagonal += angular;
	row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
	row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
	float bias = input->result->error * pair->inverse_substep_time;
	s_physlib_friction_limit_operation *op = (s_physlib_friction_limit_operation *)output->operations;
	op->maximum = input->friction_limit * pair->substep_time;
	op->opcode = k_physlib_linear_friction_opcode;
	output->terms = (__m128 *)(row + 1);
	output->operations = (unsigned long *)(op + 1);
	row->linear.m128_f32[k_physlib_row_error_lane] = bias;
}

// Adds one row that closes the gap between two points along the axis.
// Dividing the projected separation by the iteration time gives the velocity that closes the gap.
// @retail 0x31ec30
void __cdecl physlib_solver_add_linear_correction(s_physlib_linear_axis_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)output->terms;
	unsigned long *op = output->operations;
	row->linear = input->axis;
	__m128 relative_a = _mm_sub_ps(input->point_a, body_a->center);
	__m128 relative_b = _mm_sub_ps(input->point_b, body_b->center);
	__m128 angular_a = cross_axis(relative_a, input->axis);
	row->a = body_axis(angular_a, body_a);
	__m128 angular_b = cross_axis(input->axis, relative_b);
	__m128 row_angular_b = body_axis(angular_b, body_b);
	__m128 row_angular_a = _mm_load_ps((float const *)&row->a);
	row->b = row_angular_b;
	float diagonal = body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
		+ body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
		+ k_physlib_solver_diagonal_epsilon;
	float angular = sum_three(angular_diagonal_terms(row_angular_a, row->b, body_a, body_b));
	diagonal += angular;
	row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
	row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
	__m128 difference = _mm_sub_ps(input->point_b, input->point_a);
	row->linear.m128_f32[k_physlib_row_error_lane] = sum_three(_mm_mul_ps(difference, input->axis)) * pair->inverse_substep_time;
	*op = k_physlib_linear_correction_opcode;
	output->terms = (__m128 *)(row + 1);
	output->operations = op + 1;
}

// Adds one row that keeps the displacement of point A from point B along the axis between two limits.
// The row's error runs the other way, from A to B, so both limits are multiplied by the negative inverse_substep_time.
// @retail 0x31ee10
void __cdecl physlib_solver_add_linear_limits(s_physlib_linear_limit_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)output->terms;
	row->linear = input->axis;
	__m128 relative_a = _mm_sub_ps(input->point_a, body_a->center);
	__m128 relative_b = _mm_sub_ps(input->point_b, body_b->center);
	__m128 angular_a = cross_axis(relative_a, input->axis);
	store_body_axis(row->a, angular_a, body_a);
	__m128 angular_b = cross_axis(input->axis, relative_b);
	__m128 row_angular_b;
	store_body_axis(row_angular_b, angular_b, body_b);
	__m128 row_angular_a = _mm_load_ps((float const *)&row->a);
	row->b = row_angular_b;
	float diagonal = body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
		+ body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
		+ k_physlib_solver_diagonal_epsilon;
	float angular = sum_three(angular_diagonal_terms(row_angular_a, row->b, body_a, body_b));
	diagonal += angular;
	row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
	row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
	__m128 difference = _mm_sub_ps(input->point_b, input->point_a);
	row->linear.m128_f32[k_physlib_row_error_lane] = sum_three(_mm_mul_ps(difference, input->axis)) * pair->inverse_substep_time;
	float negative_scale = -pair->inverse_substep_time;
	float minimum = negative_scale * input->minimum;
	float maximum = negative_scale * input->maximum;
	s_physlib_linear_limit_operation *op = (s_physlib_linear_limit_operation *)output->operations;
	op->opcode = k_physlib_linear_limits_opcode;
	op->minimum = minimum;
	op->maximum = maximum;
	output->terms = (__m128 *)(row + 1);
	output->operations = (unsigned long *)(op + 1);
}

extern __declspec(align(16)) const float g_physlib_identity_transform[16];
#define solver_identity_axes g_physlib_identity_transform

// Adds three rows along the world axes that hold two pivots, given in the world's coordinates, together.
// @retail 0x31f3e0
void __cdecl physlib_solver_constrain_world_pivots(__m128 const *point_a, __m128 const *point_b,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)output->terms;
	unsigned long *op = output->operations;
	__m128 const *axis = (__m128 const *)solver_identity_axes;
	for (long count = k_physlib_matrix_columns; count > 0; --count, ++op, ++row, ++axis)
	{
		row->linear = *axis;
		__m128 relative_a = _mm_sub_ps(*point_a, body_a->center);
		__m128 relative_b = _mm_sub_ps(*point_b, body_b->center);
		__m128 angular_a = cross_axis(relative_a, *axis);
		store_body_axis(row->a, angular_a, body_a);
		__m128 angular_b = cross_axis(*axis, relative_b);
		__m128 row_angular_b;
		store_body_axis(row_angular_b, angular_b, body_b);
		__m128 row_angular_a = _mm_load_ps((float const *)&row->a);
		row->b = row_angular_b;
		float diagonal = body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ k_physlib_solver_diagonal_epsilon;
		float angular = sum_three(angular_diagonal_terms(row_angular_a, row->b, body_a, body_b));
		diagonal += angular;
		row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
		row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
		__m128 difference = _mm_sub_ps(*point_b, *point_a);
		row->linear.m128_f32[k_physlib_row_error_lane] = sum_three(_mm_mul_ps(difference, *axis)) * pair->inverse_substep_time;
		*op = k_physlib_linear_correction_opcode;
	}
	output->operations = op;
	output->terms = (__m128 *)row;
}

// Returns the pivot in world coordinates.
static inline __m128 transform_point(s_physlib_joint_body_transform const *transform, __m128 const &point)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->rotation[2], _mm_shuffle_ps(point, point, k_shuffle_splat_z)), transform->translation);
	__m128 y = _mm_mul_ps(transform->rotation[1], _mm_shuffle_ps(point, point, k_shuffle_splat_y));
	__m128 x = _mm_mul_ps(transform->rotation[0], _mm_shuffle_ps(point, point, k_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// Add three rows along the world axes to hold the two pivots together.
// Each pivot starts in its own body's coordinates and is transformed to world coordinates.
// @retail 0x31f160
void __cdecl physlib_solver_constrain_local_pivots(s_physlib_joint_body_transform const *transform_a,
	s_physlib_joint_body_transform const *transform_b, __m128 const *pivot_a, __m128 const *pivot_b,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output)
{
	__m128 point_a = transform_point(transform_a, *pivot_a);
	__m128 point_b = transform_point(transform_b, *pivot_b);
	s_physlib_jacobian_body_input const *body_a = pair->a;
	s_physlib_jacobian_body_input const *body_b = pair->b;
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)output->terms;
	unsigned long *op = output->operations;
	__m128 const *axis = (__m128 const *)solver_identity_axes;
	__m128 difference = _mm_sub_ps(point_b, point_a);
	for (long count = k_physlib_matrix_columns; count > 0; --count, ++op, ++row, ++axis)
	{
		row->linear = *axis;
		__m128 relative_a = _mm_sub_ps(point_a, body_a->center);
		__m128 relative_b = _mm_sub_ps(point_b, body_b->center);
		__m128 angular_a = cross_axis(relative_a, *axis);
		store_body_axis(row->a, angular_a, body_a);
		__m128 angular_b = cross_axis(*axis, relative_b);
		__m128 row_angular_a;
		if (body_b->uses_world_angular_axes)
		{
			row_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = angular_b;
		}
		else
		{
			__m128 row_angular_b;
			store_body_axis(row_angular_b, angular_b, body_b);
			row_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = row_angular_b;
		}
		float diagonal = body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ k_physlib_solver_diagonal_epsilon;
		float angular = sum_three(angular_diagonal_terms(row_angular_a, row->b, body_a, body_b));
		diagonal += angular;
		row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
		row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
		row->linear.m128_f32[k_physlib_row_error_lane] = sum_three(_mm_mul_ps(difference, *axis)) * pair->inverse_substep_time;
		*op = k_physlib_linear_correction_opcode;
	}
	output->operations = op;
	output->terms = (__m128 *)row;
}

// This fraction sets how much stored distance to shift into the normal correction before applying the limit.
// It is negative, so a negative stored distance gives a positive shift.
// The margin is extra depth in world units. The stored distance takes up new depth only when that depth exceeds
// twice the shift plus this margin. A correction smaller than the cutoff counts as zero.
#define k_physlib_contact_shift_fraction -0.050000012f
#define k_physlib_contact_correction_margin 0.001f
#define k_physlib_contact_separation_cutoff 1.0e-10f

// A mean normal of nearly unit length indicates agreement among the contact normals.
#define k_physlib_agreed_mean_normal_length_squared 0.9999f
#define k_physlib_minimum_normal_sum_length_squared 0.1f
#define k_physlib_minimum_fallback_normal_length_squared 0.9f
#define k_physlib_minimum_tangent_length_squared 0.001f
#define k_physlib_minimum_spin_radius 1.0e-6f

// Asks for a new radius after a contact point has come or gone.
#define k_physlib_friction_radius_outdated_flag 4

// The friction of two bodies in contact, kept from step to step. It is s_physlib_contact_solver_data with both
// tangents as aligned vectors.
struct s_physlib_contact_friction_state
{
	unsigned long flags;
	float tangent_impulse_a, tangent_bias_a, tangent_impulse_b, tangent_bias_b, spin_impulse;
	float angular_bias, radius;
	__m128 tangent_a, tangent_b;
};

// The two bodies and the step settings that the contact builder reads.
// The four times in s_physlib_solver_step_times follow the body pointers. The builder also takes full_step_time,
// in seconds, as the limit in world units of the shift between a contact's stored distance and its correction.
// coupling_scale multiplies the coupling of two normals that are solved together. inverse_iteration_count
// gives each iteration an equal share of the friction limit.
struct s_physlib_contact_solver_input : s_physlib_constraint_row_input
{
	float full_step_time, inverse_full_step_time, coupling_scale, inverse_iteration_count;
};

// Starts the operations of two bodies' contacts, as s_physlib_constraint_operation_header in physlib_solver_dispatch.h
// does for a joint. The solver writes each contact's result into its property record.
struct s_physlib_contact_operation_header
{
	unsigned long opcode;
	__m128 *terms;
	s_physlib_contact_property *properties;
	s_physlib_jacobian_body_input const *a, *b;
	long property_stride;
};
CHECK_SIZE(s_physlib_contact_operation_header, k_physlib_contact_operation_header_bytes);
CHECK_SIZE(s_physlib_contact_property, 28);
CHECK_SIZE(s_physlib_contact_friction_state, 64);
CHECK_OFFSET(s_physlib_contact_property, flags, 24);
CHECK_OFFSET(s_physlib_contact_friction_state, tangent_a, 32);

// Store the axis in the coordinates of the body's angular velocity.
// The aligned stores and inline helpers below match the original's code.
static inline void physlib_contact_store_local_axis(__m128 &result, __m128 const &axis, s_physlib_jacobian_body_input const *body)
{
	if (body->uses_world_angular_axes)
		_mm_store_ps((float *)&result, axis);
	else
		_mm_store_ps((float *)&result, rotated_axis(axis, body));
}

// Gives the direction with a length of one. One Newton step refines the reciprocal square root.
static __forceinline __m128 normalized_axis(__m128 const &axis)
{
	__m128 square = _mm_mul_ps(axis, axis);
	__m128 xy = _mm_add_ss(_mm_shuffle_ps(square, square, k_shuffle_splat_y), square);
	__m128 length_squared = _mm_add_ss(_mm_shuffle_ps(square, square, k_shuffle_splat_z), xy);
	__m128 reciprocal = _mm_rsqrt_ss(length_squared);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(length_squared, reciprocal), reciprocal));
	__m128 factor = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), reciprocal), correction);
	return _mm_mul_ps(_mm_shuffle_ps(factor, factor, k_shuffle_splat_x), axis);
}

// Return the three terms whose sum gives the coupling of two rows.
// Coupling measures how much an impulse of one along either row changes the velocity along the other.
// Pairs of contact normals and pairs of friction axes both use it.
// Only normals scale the coupling. Inverting the two rows together gives the factor
// for the other row's error in each impulse.
static __forceinline __m128 linear_coupling_terms(s_physlib_linear_jacobian_row const *a,
	s_physlib_linear_jacobian_row const *b, s_physlib_jacobian_body_input const *body_a,
	s_physlib_jacobian_body_input const *body_b)
{
	__m128 linear = _mm_mul_ps(a->linear, b->linear);
	__m128 inverse_a = _mm_set_ss(body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]);
	__m128 inverse_b = _mm_set_ss(body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]);
	__m128 linear_terms_b = _mm_mul_ps(_mm_shuffle_ps(inverse_b, inverse_b, k_shuffle_splat_x), linear);
	__m128 linear_terms_a = _mm_mul_ps(_mm_shuffle_ps(inverse_a, inverse_a, k_shuffle_splat_x), linear);
	__m128 linear_terms = _mm_add_ps(linear_terms_a, linear_terms_b);
	__m128 angular_b = _mm_mul_ps(_mm_mul_ps(a->b, b->b), body_b->inverse_inertia);
	__m128 angular_a = _mm_mul_ps(_mm_mul_ps(a->a, b->a), body_a->inverse_inertia);
	return _mm_add_ps(_mm_add_ps(angular_a, angular_b), linear_terms);
}

// Returns the change along one row for a unit impulse along the other.
static __forceinline float linear_coupling(s_physlib_linear_jacobian_row const *a,
	s_physlib_linear_jacobian_row const *b, s_physlib_jacobian_body_input const *body_a,
	s_physlib_jacobian_body_input const *body_b)
{
	return sum_three(linear_coupling_terms(a, b, body_a, body_b));
}

// Gives the coupling of the two friction axes.
// The output reference keeps the coupling separate from the inverse determinant to match the original's code.
static __forceinline void physlib_contact_compute_tangent_coupling(float &result,
	s_physlib_linear_jacobian_row const *a,
	s_physlib_linear_jacobian_row const *b, s_physlib_jacobian_body_input const *body_a,
	s_physlib_jacobian_body_input const *body_b)
{
	__m128 value = linear_coupling_terms(a, b, body_a, body_b);
	__m128 xy = _mm_add_ss(_mm_shuffle_ps(value, value, k_shuffle_splat_y), value);
	__m128 xyz = _mm_add_ss(_mm_shuffle_ps(value, value, k_shuffle_splat_z), xy);
	_mm_store_ss(&result, xyz);
}

// Store the friction radius as a float. The wider argument preserves the original's store sequence.
static __forceinline void physlib_contact_store_friction_radius(float &result, double value)
{
	result = value;
}

// Return the smaller of the two values.
// These helpers take values by copy to match the original's code.
static __forceinline float contact_minimum(float a, float b)
{
	return a < b ? a : b;
}

// Negates the adjusted gap for the normal velocity correction.
static __forceinline float physlib_contact_negate_separation(float value)
{
	return -value;
}

// Advances the write position past the last word of the operation.
static __forceinline void physlib_contact_advance_operation_cursor(unsigned long *volatile &cursor, unsigned long *position)
{
	cursor = position + 1;
}

// Writes the rows and operations for all contact points of two bodies.
// The caller supplies at least one point, with properties in the same order.
// A point with nonzero flags must immediately follow an unpaired point with zero flags.
// The builder replaces the preceding operation with one that solves both normals together.
// Each contact gets a normal row to keep the bodies apart and an updated stored distance.
// A positive friction limit adds two sliding rows at the mean contact position and, for spaced contacts, a spin row.
// A bad fallback normal or tangent disables friction but leaves the rows in place.
// @retail 0x31f620
void __cdecl physlib_contact_build(void const *points_, long count,
	void *properties_, void *solver_data_, void const *input_, void *output_)
{
	s_physlib_solver_contact_point const *points = (s_physlib_solver_contact_point const *)points_;
	s_physlib_contact_property *properties = (s_physlib_contact_property *)properties_;
	s_physlib_contact_friction_state *state = (s_physlib_contact_friction_state *)solver_data_;
	s_physlib_contact_solver_input const *input = (s_physlib_contact_solver_input const *)input_;
	s_physlib_solver_output_cursors *output = (s_physlib_solver_output_cursors *)output_;
	s_physlib_jacobian_body_input const *body_a = input->a;
	s_physlib_jacobian_body_input const *body_b = input->b;
	float total_impulse = 0.0f;
	float inverse_count = PORT_ROUNDED(1.0f / count); /* PORT_ROUNDED and PORT_ROUND mark what the original stores. */

	// The header links this set of rows to the bodies and the result slot for each contact.
	__m128 *first_terms = output->terms;
	s_physlib_contact_operation_header *header = (s_physlib_contact_operation_header *)output->operations;
	header->properties = properties;
	header->opcode = k_physlib_solver_header_opcode;
	header->a = body_a;
	header->b = body_b;
	header->property_stride = sizeof(*properties);
	header->terms = first_terms;
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)output->terms;
	float total_friction = 0.0f;
	__m128 position_sum = _mm_setzero_ps();
	__m128 normal_sum = _mm_setzero_ps();
	// The volatile accesses keep the cursor on the stack to match the original's code.
	unsigned long *op = (unsigned long *)(header + 1);
	s_physlib_solver_contact_point const *point = points;
	s_physlib_contact_property *property = properties;

	// Each normal impulse can also turn both bodies.
	for (long remaining = count; --remaining >= 0; ++point, ++property, ++row)
	{
		s_physlib_linear_jacobian_row *previous_row = row - 1;
		row->linear = point->normal;
		__m128 relative_a = _mm_sub_ps(point->position, body_a->center);
		__m128 relative_b = _mm_sub_ps(point->position, body_b->center);
		__m128 angular_a = cross_axis(relative_a, point->normal);
		physlib_contact_store_local_axis(row->a, angular_a, body_a);
		__m128 angular_b = cross_axis(point->normal, relative_b);
		__m128 normal_angular_a;
		if (body_b->uses_world_angular_axes)
		{
			normal_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = angular_b;
		}
		else
		{
			__m128 row_angular_b;
			store_body_axis(row_angular_b, angular_b, body_b);
			normal_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = row_angular_b;
		}
		// The volatile read preserves the original order of the two inverse masses.
		float diagonal = *(float const volatile *)&body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane] + k_physlib_solver_diagonal_epsilon;
		diagonal += sum_three(angular_diagonal_terms(normal_angular_a, row->b, body_a, body_b));
		row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
		row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
		total_friction += property->friction;
		total_impulse += property->impulse;

		// The stored distance starts as separation plus bias. The correction works on gap, the current separation
		// minus the stored distance, so depth that is already stored is not corrected at once.
		// Each step shifts part of the stored distance into the correction. A deep contact comes apart over many steps.
		// excess_depth is how much deeper the contact is than its stored distance, less the bias. If it is large, it
		// moves out of the correction and into the stored distance. Only a nonpositive remainder is stored.
		float distance = property->distance;
		float gap = PORT_ROUNDED(point->position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] -
			distance);
		float excess_depth = PORT_ROUNDED(-property->bias - gap);
		float shift = PORT_ROUNDED(contact_minimum(distance * k_physlib_contact_shift_fraction, input->full_step_time));
		float adjusted_distance = PORT_ROUNDED(distance + shift);
		float separation = gap - shift;
		if (shift + shift + k_physlib_contact_correction_margin < excess_depth)
		{
			adjusted_distance -= excess_depth;
			PORT_ROUND(adjusted_distance);
			separation += excess_depth;
		}
		if (fabs(separation) < k_physlib_contact_separation_cutoff)
			separation = 0.0f;
		property->distance = adjusted_distance < 0.0f ? adjusted_distance : 0.0f;
		position_sum = _mm_add_ps(position_sum, point->position);
		normal_sum = _mm_add_ps(normal_sum, point->normal);
		row->linear.m128_f32[k_physlib_row_error_lane] = physlib_contact_negate_separation(separation) * input->inverse_substep_time;

		// A nonzero flag pairs this normal with the previous one.
		if (!property->flags)
		{
			unsigned long *operation = *(unsigned long * const volatile *)&op;
			*operation = k_physlib_contact_normal_opcode;
			physlib_contact_advance_operation_cursor(op, operation);
		}
		else
		{
			// Replace the preceding single-row operation with one that solves both normals.
			float coupling = linear_coupling(row, previous_row, body_a, body_b) * input->coupling_scale;
			unsigned long *operation = *(unsigned long * const volatile *)&op;
			// The cursor points at the coupling word, one word past the previous opcode.
			((s_physlib_normal_pair_operation *)(operation - 1))->opcode = k_physlib_contact_normal_pair_opcode;
			float previous_diagonal = previous_row[0].b.m128_f32[k_physlib_row_diagonal_lane];
			// The mixed precision matches the original's code.
			double current_diagonal = row->b.m128_f32[k_physlib_row_diagonal_lane];
			float inverse_determinant = 1.0f / (float)(previous_diagonal * current_diagonal - coupling * coupling);
			previous_row[0].b.m128_f32[k_physlib_row_own_factor_lane] = inverse_determinant * current_diagonal;
			PORT_ROUND(inverse_determinant); /* stored after the first product */
			row->b.m128_f32[k_physlib_row_own_factor_lane] = inverse_determinant * previous_diagonal;
			((s_physlib_normal_pair_operation *)(operation - 1))->coupling = -(inverse_determinant * coupling);
			physlib_contact_advance_operation_cursor(op, operation);
		}
	}

	// The mean friction coefficient scales the total normal impulse.
	float friction_limit = (total_friction * inverse_count) * total_impulse;
	if (friction_limit > 0.0f)
	{
		// Use the first normal if the normals agree closely or nearly cancel, otherwise their normalized sum.
		// If they nearly cancel and the first normal is too short, use the world Y axis and disable friction.
		float normal_length_squared = sum_three(_mm_mul_ps(normal_sum, normal_sum));
		__m128 normal;
		if ((inverse_count * inverse_count) * normal_length_squared > k_physlib_agreed_mean_normal_length_squared)
			normal = points->normal;
		else if (normal_length_squared > k_physlib_minimum_normal_sum_length_squared)
			normal = normalized_axis(normal_sum);
		else
		{
			normal = points->normal;
			if (sum_three(_mm_mul_ps(normal, normal)) < k_physlib_minimum_fallback_normal_length_squared)
			{
				normal = _mm_setzero_ps();
				normal.m128_f32[1] = 1.0f;
				friction_limit = 0.0f;
			}
		}

		// The two tangents span the contact surface. The first starts with the tangent stored for this pair.
		float tangent_length_squared;
		bool retry;
		do
		{
			// Rebuilding a degenerate tangent disables friction for this step.
			state->tangent_b = cross_axis(state->tangent_a, normal);
			tangent_length_squared = sum_three(_mm_mul_ps(state->tangent_b, state->tangent_b));
			retry = !(tangent_length_squared > k_physlib_minimum_tangent_length_squared);
			if (retry)
			{
				long smallest = 0, first = 1, second = 2;
				float smallest_value = (float)fabs(normal.m128_f32[0]);
				float y = (float)fabs(normal.m128_f32[1]);
				float z = (float)fabs(normal.m128_f32[2]);
				if (y < smallest_value) { first = smallest; smallest = 1; smallest_value = y; }
				if (z < smallest_value) { second = smallest; smallest = 2; }
				state->tangent_a.m128_f32[smallest] = 0.0f;
				state->tangent_a.m128_f32[first] = normal.m128_f32[second];
				state->tangent_a.m128_f32[second] = -normal.m128_f32[first];
				friction_limit = 0.0f;
			}
		} while (retry);
		state->tangent_b = normalized_axis(state->tangent_b);
		state->tangent_a = cross_axis(normal, state->tangent_b);

		// Sliding friction acts at the center of the contacts.
		__m128 inverse_count_lane = _mm_set_ss(inverse_count);
		__m128 mean_point = _mm_mul_ps(_mm_shuffle_ps(inverse_count_lane, inverse_count_lane, k_shuffle_splat_x), position_sum);
		row->linear = _mm_load_ps((float const *)&state->tangent_a);
		__m128 relative_a = _mm_sub_ps(mean_point, body_a->center);
		__m128 relative_b = _mm_sub_ps(mean_point, body_b->center);
		__m128 angular_a = cross_axis(relative_a, state->tangent_a);
		physlib_contact_store_local_axis(row->a, angular_a, body_a);
		__m128 angular_b = cross_axis(state->tangent_a, relative_b);
		__m128 first_tangent_angular_a;
		if (body_b->uses_world_angular_axes)
		{
			first_tangent_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = angular_b;
		}
		else
		{
			__m128 row_angular_b;
			store_body_axis(row_angular_b, angular_b, body_b);
			first_tangent_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = row_angular_b;
		}
		float diagonal = body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane] + k_physlib_solver_diagonal_epsilon;
		diagonal += sum_three(angular_diagonal_terms(first_tangent_angular_a, row->b, body_a, body_b));
		row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
		row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
		row->linear.m128_f32[k_physlib_row_error_lane] = state->tangent_bias_a * input->inverse_substep_time;
		++row;

		// The second tangent resists sliding perpendicular to the first.
		row->linear = state->tangent_b;
		relative_a = _mm_sub_ps(mean_point, body_a->center);
		relative_b = _mm_sub_ps(mean_point, body_b->center);
		angular_a = cross_axis(relative_a, state->tangent_b);
		physlib_contact_store_local_axis(row->a, angular_a, body_a);
		angular_b = cross_axis(state->tangent_b, relative_b);
		__m128 second_tangent_angular_a;
		if (body_b->uses_world_angular_axes)
		{
			second_tangent_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = angular_b;
		}
		else
		{
			__m128 row_angular_b;
			store_body_axis(row_angular_b, angular_b, body_b);
			second_tangent_angular_a = _mm_load_ps((float const *)&row->a);
			row->b = row_angular_b;
		}
		diagonal = body_a->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane]
			+ body_b->inverse_inertia.m128_f32[k_physlib_body_inverse_mass_lane] + k_physlib_solver_diagonal_epsilon;
		diagonal += sum_three(angular_diagonal_terms(second_tangent_angular_a, row->b, body_a, body_b));
		row->b.m128_f32[k_physlib_row_diagonal_lane] = diagonal;
		row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / diagonal;
		row->linear.m128_f32[k_physlib_row_error_lane] = state->tangent_bias_b * input->inverse_substep_time;
		++row;

		// The solver treats both directions of sliding together.
		float coupling;
		physlib_contact_compute_tangent_coupling(coupling, row - 1, row - 2, body_a, body_b);
		float maximum_friction = friction_limit * input->inverse_iteration_count;
		s_physlib_contact_friction_operation *friction_op = (s_physlib_contact_friction_operation *)op;
		friction_op->opcode = k_physlib_contact_friction_opcode;
		float first_diagonal = row[-2].b.m128_f32[k_physlib_row_diagonal_lane];
		float second_diagonal = row[-1].b.m128_f32[k_physlib_row_diagonal_lane];
		float inverse_determinant = 1.0f / (first_diagonal * second_diagonal - coupling * coupling);
		row[-2].b.m128_f32[k_physlib_row_own_factor_lane] = inverse_determinant * second_diagonal;
		PORT_ROUND(inverse_determinant); /* stored after the first product */
		row[-1].b.m128_f32[k_physlib_row_own_factor_lane] = inverse_determinant * first_diagonal;
		friction_op->results = &state->tangent_impulse_a;
		friction_op->coupling = -(inverse_determinant * coupling);
		friction_op->maximum = maximum_friction;
		friction_op->result_stride = k_physlib_solver_result_stride;

		// The two tangents use five words. Turning friction adds the radius as a sixth.
		unsigned long *next_op = op + k_physlib_contact_friction_operation_size / (long)sizeof(*op);
		if (count > 1)
		{
			bool radius_valid = true;
			// Recompute the mean distance from the contact center. A small radius skips spin and leaves the retry flag
			// set.
			while (state->flags & k_physlib_friction_radius_outdated_flag)
			{
				state->radius = 0.0f;
				s_physlib_solver_contact_point const *point = points;
				for (long remaining = count; --remaining >= 0; ++point)
				{
					__m128 distance = _mm_sub_ps(point->position, mean_point);
					__m128 square = _mm_mul_ps(distance, distance);
					__m128 xy = _mm_add_ss(_mm_shuffle_ps(square, square, k_shuffle_splat_y), square);
					__m128 squared = _mm_add_ss(_mm_shuffle_ps(square, square, k_shuffle_splat_z), xy);
					__m128 root = _mm_sqrt_ss(squared);
					float length;
					_mm_store_ss(&length, root);
					state->radius += length;
				}
				state->radius *= inverse_count;
				if (state->radius < k_physlib_minimum_spin_radius)
				{
					radius_valid = false;
					break;
				}
				state->flags &= ~k_physlib_friction_radius_outdated_flag;
			}

			// Spaced contacts can resist twisting about the shared normal.
			if (radius_valid)
			{
				s_physlib_angular_jacobian_row *angular_row = (s_physlib_angular_jacobian_row *)row;
				physlib_contact_store_local_axis(angular_row->a, normal, body_a);
				__m128 negative_normal = _mm_xor_ps(normal, *(__m128 const *)solver_sign_bits);
				store_body_axis(angular_row->b, negative_normal, body_b);
				angular_row->a.m128_f32[k_physlib_row_mass_lane] = 1.0f / (sum_three(angular_diagonal_terms(
					angular_row->a, angular_row->b, body_a, body_b)) + k_physlib_solver_diagonal_epsilon);
				float inverse_radius = 1.0f / state->radius;
				physlib_contact_store_friction_radius(friction_op->radius, state->radius);
				friction_op->opcode = k_physlib_contact_friction_with_spin_opcode;
				angular_row->a.m128_f32[k_physlib_row_mass_lane] *= inverse_radius;
				angular_row->b.m128_f32[k_physlib_row_error_lane] = state->angular_bias * input->inverse_substep_time;
				row = (s_physlib_linear_jacobian_row *)(angular_row + 1);
				next_op = (unsigned long *)friction_op + k_physlib_spin_friction_operation_size / (long)sizeof(*op);
			}
			else
			{
				output->terms = (__m128 *)row;
				output->operations = next_op;
				return;
			}
		}
		output->operations = next_op;
		output->terms = (__m128 *)row;
		return;
	}
	output->operations = op;
	output->terms = (__m128 *)row;
}
