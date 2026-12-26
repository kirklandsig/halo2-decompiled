/* The builders of constraints turn the transforms and masses of two bodies into Jacobian rows and solver
   operations for the pivots, the friction and the limits of a joint. */

#ifndef HAVOK_SOLVER_ROWS_H
#define HAVOK_SOLVER_ROWS_H

#include <xmmintrin.h>
#include "layout_checks.h"

// The fourth component of inverse inertia holds inverse mass. The transform starts with the center
// position followed by the three rotation vectors.
struct s_havok_jacobian_body_input
{
	unsigned char unknown00[12];
	unsigned char axes_already_local;
	unsigned char unknown0d[35];
	__m128 inverse_inertia;
	__m128 center;
	__m128 rotation[3];
};
struct s_havok_constraint_row_input
{
	s_havok_jacobian_body_input const *a;
	s_havok_jacobian_body_input const *b;
	float velocity_scale;
	float error_scale;
};
struct s_havok_solver_output_cursors
{
	__m128 *terms;
	unsigned long *operations;
};
struct s_havok_angular_jacobian_row { __m128 a, b; };
struct s_havok_linear_jacobian_row { __m128 linear, a, b; };
struct s_havok_friction_limit_operation { unsigned long opcode; float value; };
struct s_havok_angular_limit_operation { unsigned long opcode; float minimum, maximum, softness; };

struct s_havok_angular_alignment_input { __m128 error_a, error_b, axis; };
struct s_havok_angular_limit_input { __m128 axis; float minimum, maximum, error; };
struct s_havok_friction_axis_result { float unused, error; };
struct s_havok_angular_friction_input
{
	__m128 const *axes;
	s_havok_friction_axis_result const *values;
	float friction_limit;
	long count;
};
struct s_havok_linear_friction_input
{
	__m128 point, axis;
	float friction_limit;
	float const *result;
};
struct s_havok_linear_axis_input { __m128 point_a, point_b, axis; };
struct s_havok_linear_limit_input : s_havok_linear_axis_input { float minimum, maximum; };
struct s_havok_joint_body_transform { __m128 rotation[3], translation; };

CHECK_OFFSET(s_havok_jacobian_body_input, inverse_inertia, 0x30);
CHECK_OFFSET(s_havok_jacobian_body_input, rotation, 0x50);
CHECK_SIZE(s_havok_jacobian_body_input, 0x80);
CHECK_SIZE(s_havok_angular_jacobian_row, 0x20);
CHECK_SIZE(s_havok_linear_jacobian_row, 0x30);

/* Each builder writes its rows at output->terms and its operation at output->operations, and moves both on. */

/* One row that turns the bodies until the two error vectors stand at a right angle. */
void __cdecl havok_solver_add_angular_correction(s_havok_angular_alignment_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* One row for each axis. They share the friction limit. */
void __cdecl havok_solver_add_angular_friction(s_havok_angular_friction_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Friction along one axis at a point that both bodies share. */
void __cdecl havok_solver_add_linear_friction(s_havok_linear_friction_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Closes the distance between the two points along the axis. */
void __cdecl havok_solver_add_linear_correction(s_havok_linear_axis_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Keeps the distance between the two points along the axis within the limits. */
void __cdecl havok_solver_add_linear_limits(s_havok_linear_limit_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Keeps the angle around the axis within the limits. */
void __cdecl havok_solver_add_angular_limits(s_havok_angular_limit_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Three rows along the world's axes hold two pivots together. Each pivot is given in its own body's coordinates. */
void __cdecl havok_solver_constrain_local_pivots(s_havok_joint_body_transform const *transform_a,
	s_havok_joint_body_transform const *transform_b, __m128 const *pivot_a, __m128 const *pivot_b,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* The same for two pivots in the world's coordinates. */
void __cdecl havok_solver_constrain_world_pivots(__m128 const *point_a, __m128 const *point_b,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

#endif
