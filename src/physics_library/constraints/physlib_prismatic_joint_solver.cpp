// @flags /O2 /GL-
// A prismatic joint lets two bodies slide along one axis while holding their relative orientation.

#include "physlib_constraint_builders.h"
#include "physlib_joint_solver.h"

// Builds the solver rows for a slider. Each row describes one direction in which
// the joint controls the relative motion of the two bodies.
// Each of the three angular rows pairs a desired axis of B with a different current
// axis of B. Their dot product measures the error because those axes are perpendicular
// when the frames align.
// Two linear rows correct only the offset across the slide axis. Travel limits and optional
// friction act along the axis.
// @retail 0x314fc0
void c_physlib_prismatic::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	// The header and row writers use different views of the same body pair and output cursors.
	// The seven result slots are eight bytes apart. The last slot belongs to friction.
	physlib_solver_begin_joint((s_physlib_joint_solver_pair const *)input,
		(s_physlib_joint_operation_cursors *)output, (long)results, k_physlib_solver_result_stride);
	void *second = body_b;
	void *first = body_a;
	c_query_transform const *second_frame = physlib_constraint_get_body_transform(second);
	{
		s_physlib_rotation_matrix frame;

		// The transform's three axes and the joint's relative rotation each hold the three columns of an
		// s_physlib_rotation.
		frame.physlib_rotation_multiply((s_physlib_rotation const *)physlib_constraint_get_body_transform(first)->axes,
			(s_physlib_rotation const *)relative_rotation);
		s_physlib_angular_alignment_input angular;
		angular.direction_a = frame.columns.m_col0.m_quad;
		angular.direction_b = second_frame->axes[1];
		angular.axis = frame.columns.m_col2.m_quad;
		physlib_solver_add_angular_correction(&angular, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
		s_physlib_angular_alignment_input other;
		other.direction_a = frame.columns.m_col1.m_quad;
		other.direction_b = second_frame->axes[2];
		other.axis = angular.direction_a;
		physlib_solver_add_angular_correction(&other, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
		other.axis = other.direction_a;
		other.direction_a = angular.axis;
		other.direction_b = second_frame->axes[0];
		physlib_solver_add_angular_correction(&other, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}

	// Project pivot A onto the slide line through pivot B so both transverse rows
	// apply at A's position along body B's line instead of at pivot B.
	c_transformed_point point_a, point_b;
	point_a.transform(physlib_constraint_get_body_transform(first), &pivot_a);
	point_b.transform(physlib_constraint_get_body_transform(second), &pivot_b);
	s_physlib_turned_direction axis;
	axis.rotate(physlib_constraint_get_body_transform(second), &axis_b);
	__m128 product = _mm_mul_ps(_mm_sub_ps(point_a.value, point_b.value), axis.value);
	__m128 y = _mm_shuffle_ps(product, product, k_physlib_splat_y);
	__m128 z = _mm_shuffle_ps(product, product, k_physlib_splat_z);
	__m128 projection = _mm_add_ss(z, _mm_add_ss(y, product));
	{
		s_physlib_linear_axis_input linear;
		linear.point_a = point_a.value;
		linear.point_b = _mm_add_ps(point_b.value,
			_mm_mul_ps(_mm_shuffle_ps(projection, projection, k_physlib_splat_x), axis.value));
		// The rotated direction goes straight into the solver row's axis vector.
		((s_physlib_turned_direction *)&linear.axis)->rotate(physlib_constraint_get_body_transform(second), &perpendicular_b);
		physlib_solver_add_linear_correction(&linear, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);

		// The slide axis crossed with the first transverse axis gives the second transverse axis.
		__m128 transverse = linear.axis, slide = axis.value;
		__m128 transverse_yzx = _mm_shuffle_ps(transverse, transverse, k_joint_shuffle_yzx);
		__m128 slide_zxy = _mm_shuffle_ps(slide, slide, k_joint_shuffle_zxy);
		__m128 first_product = _mm_mul_ps(slide_zxy, transverse_yzx);
		__m128 transverse_zxy = _mm_shuffle_ps(transverse, transverse, k_joint_shuffle_zxy);
		__m128 slide_yzx = _mm_shuffle_ps(slide, slide, k_joint_shuffle_yzx);
		linear.axis = _mm_sub_ps(_mm_mul_ps(slide_yzx, transverse_zxy), first_product);
		physlib_solver_add_linear_correction(&linear, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}

	// The remaining rows limit travel and, with friction, resist sliding along the axis.
	{
		s_physlib_linear_limit_input range;
		range.point_a = point_a.value;
		range.point_b = point_b.value;
		range.minimum = minimum;
		range.maximum = maximum;
		range.axis = axis.value;
		physlib_solver_add_linear_limits(&range, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}
	if (friction > 0.0f)
	{
		s_physlib_linear_friction_input friction_row;
		friction_row.point = point_a.value;
		friction_row.axis = axis.value;
		friction_row.friction_limit = friction;
		friction_row.result = (s_physlib_friction_axis_result const *)&results[k_physlib_prismatic_results - 1];
		physlib_solver_add_linear_friction(&friction_row, (s_physlib_constraint_row_input const *)input,
			(s_physlib_solver_output_cursors *)output);
	}
}
