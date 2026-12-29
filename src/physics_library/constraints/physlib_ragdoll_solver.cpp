// @flags /O2 /GL-
// A ragdoll joint connects two body parts at a pivot on each.
// The ragdoll solver keeps the two pivots together and limits swing and twist in world space.
// Each solver row describes one restriction on the motion of the two parts.
// Swing tilts the twist axes of the two bodies apart. Twist turns one body against the other around those axes.

#include "physlib_joint_solver.h"
#include <math.h>

// Float epsilon, 2^-23. A cross product with a smaller squared length comes from two axes that are nearly parallel or antiparallel.
#define k_minimum_swing_axis_length_squared 1.1920928955078125e-7f
// No cosine reaches this value. The cone limits swing only through the lower bound on the cosine.
#define k_unreachable_cosine 100.0f

enum
{
	_ragdoll_pivot = 0,
	_ragdoll_plane_axis = 1,
	_ragdoll_twist_axis = 2,
	k_physlib_ragdoll_vector_count = 3
};

// Scales all components of a joint axis by the same factor.
static __forceinline __m128 scale_joint_axis(float factor, __m128 const &axis)
{
	__m128 scalar = _mm_set_ss(factor);
	return _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, k_physlib_splat_x), axis);
}

// Adds two limits on how far the ragdoll joint can swing.
// The cone limits the angle between the twist axes by setting a lower bound on its cosine.
// The plane limits use the sine of the angle from B's plane to A's twist axis.
// B's plane axis is perpendicular to that plane.
// Both limits pass the measurement in range.measured. The casts give the row builder access to
// the two bodies, the time per iteration and the pointers to the next row and operation.
// The solver skips a limit when the cross product is too small to give a stable rotation axis.
// @retail 0x312e00
void c_physlib_ragdoll::build_swing_limits(__m128 const &world_twist_axis_a, __m128 const &world_twist_axis_b,
	__m128 const &world_plane_axis_b,
	s_physlib_solver_input const *input, s_physlib_solver_output *output) const
{
	{
		__m128 axis = joint_cross(world_twist_axis_a, world_twist_axis_b);
		float axis_length_squared;
		_mm_store_ss(&axis_length_squared, joint_sum_three(_mm_mul_ps(axis, axis)));
		if (!(axis_length_squared < k_minimum_swing_axis_length_squared))
		{
			s_physlib_angular_limit_input range;
			float swing_cosine;
			_mm_store_ss(&swing_cosine, joint_sum_three(_mm_mul_ps(world_twist_axis_a, world_twist_axis_b)));
			range.axis = scale_joint_axis(1.0f / sqrtf(axis_length_squared), axis);
			range.measured = swing_cosine;
			range.minimum = cone_limit;
			range.maximum = k_unreachable_cosine;
			physlib_solver_add_angular_limits(&range, (s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
		}
	}
	{
		__m128 axis = joint_cross(world_twist_axis_a, world_plane_axis_b);
		float axis_length_squared;
		_mm_store_ss(&axis_length_squared, joint_sum_three(_mm_mul_ps(axis, axis)));
		if (!(axis_length_squared < k_minimum_swing_axis_length_squared))
		{
			s_physlib_angular_limit_input range;
			float plane_angle_sine;
			_mm_store_ss(&plane_angle_sine, joint_sum_three(_mm_mul_ps(world_twist_axis_a, world_plane_axis_b)));
			range.axis = scale_joint_axis(1.0f / sqrtf(axis_length_squared), axis);
			range.measured = plane_angle_sine;
			range.minimum = plane_low;
			range.maximum = plane_high;
			physlib_solver_add_angular_limits(&range, (s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
		}
	}
}

// Writes the solver rows of the whole joint: the swing limits, the twist limit, the rows that hold the pivots together
// and, with positive friction, one row along each axis of body A.
// Twist is the turn from B's plane axis to A's around the bisector of their world twist axes.
// The friction rows read the previous step's errors starting at result index 6.
// Normally three limit rows and three pivot rows precede them. Each skipped swing limit moves
// the friction results one place earlier, but the read still starts at index 6.
// @retail 0x312fe0
void c_physlib_ragdoll::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	// The joint header and the individual rows use different views of the same solver records.
	physlib_solver_begin_joint((s_physlib_joint_solver_pair const *)input, (s_physlib_joint_operation_cursors *)output, (long)results, k_physlib_solver_result_stride);
	s_physlib_joint_body_view const *first_body = (s_physlib_joint_body_view const *)body_a;
	// The joint stores each body's pivot, plane axis and twist axis consecutively. Only the pivot needs translation.
	__m128 world_a[k_physlib_ragdoll_vector_count], world_b[k_physlib_ragdoll_vector_count];
	rotate_joint_vectors(world_a, &pivot_a, first_body->transform(), k_physlib_ragdoll_vector_count);
	world_a[_ragdoll_pivot] = _mm_add_ps(world_a[_ragdoll_pivot], first_body->transform()->translation);
	rotate_joint_vectors(world_b, &pivot_b, ((s_physlib_joint_body_view const *)body_b)->transform(), k_physlib_ragdoll_vector_count);
	world_b[_ragdoll_pivot] = _mm_add_ps(world_b[_ragdoll_pivot], ((s_physlib_joint_body_view const *)body_b)->transform()->translation);

	build_swing_limits(world_a[_ragdoll_twist_axis], world_b[_ragdoll_twist_axis], world_b[_ragdoll_plane_axis], input, output);

	// Project B's plane axis onto the plane perpendicular to the twist bisector.
	{
		s_physlib_angular_limit_input range;
		range.axis = world_a[_ragdoll_twist_axis]; // Replaced by the bisector below before anything reads it.
		__m128 axis = joint_normalize(_mm_add_ps(world_b[_ragdoll_twist_axis], world_a[_ragdoll_twist_axis]));
		__m128 perpendicular = joint_cross(axis, world_b[_ragdoll_plane_axis]);
		__m128 reference = joint_cross(perpendicular, axis);
		__m128 &along = reference;
		range.minimum = twist_low;
		range.maximum = twist_high;
		// Both projections carry the same scale. It cancels in exact atan2.
		// The approximation adds a small constant to the denominator, so the scale can affect the result.
		float scaled_sine = joint_dot(perpendicular, world_a[_ragdoll_plane_axis]);
		float scaled_cosine = joint_dot(along, world_a[_ragdoll_plane_axis]);
		range.measured = physlib_approximate_atan2(scaled_sine, scaled_cosine);
		range.axis = axis;
		physlib_solver_add_angular_limits(&range, (s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
	}

	physlib_solver_constrain_world_pivots(&world_a[_ragdoll_pivot], &world_b[_ragdoll_pivot],
		(s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);

	if (friction > 0.0f)
	{
		s_physlib_angular_friction_input friction_rows;
		friction_rows.friction_limit = friction;
		friction_rows.axes = first_body->transform()->rotation;
		friction_rows.count = k_friction_row_count;
		friction_rows.axis_results = (s_physlib_friction_axis_result const *)&results[k_frictionless_result_count];
		physlib_solver_add_angular_friction(&friction_rows,
			(s_physlib_constraint_row_input const *)input, (s_physlib_solver_output_cursors *)output);
	}
}
