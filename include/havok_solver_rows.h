// Constraint builders use body transforms and mass properties to write Jacobian rows and
// solver operations for joint pivots, friction and limits.
#ifndef HAVOK_SOLVER_ROWS_H
#define HAVOK_SOLVER_ROWS_H
#include <xmmintrin.h>
#include <stddef.h>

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
	float velocity;
	long count;
};
struct s_havok_linear_friction_input
{
	__m128 point, axis;
	float velocity;
	float const *result;
};
struct s_havok_linear_axis_input { __m128 point_a, point_b, axis; };
struct s_havok_linear_limit_input : s_havok_linear_axis_input { float minimum, maximum; };
struct s_havok_joint_body_transform { __m128 rotation[3], translation; };

typedef char solver_body_inverse_offset[offsetof(s_havok_jacobian_body_input, inverse_inertia) == 0x30 ? 1 : -1];
typedef char solver_body_rotation_offset[offsetof(s_havok_jacobian_body_input, rotation) == 0x50 ? 1 : -1];
typedef char solver_body_prefix_size[sizeof(s_havok_jacobian_body_input) == 0x80 ? 1 : -1];
typedef char solver_angular_row_size[sizeof(s_havok_angular_jacobian_row) == 0x20 ? 1 : -1];
typedef char solver_linear_row_size[sizeof(s_havok_linear_jacobian_row) == 0x30 ? 1 : -1];

void __cdecl havok_solver_add_angular_correction(s_havok_angular_alignment_input const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_add_angular_friction(s_havok_angular_friction_input const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_add_linear_friction(s_havok_linear_friction_input const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_add_linear_correction(s_havok_linear_axis_input const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_add_linear_limits(s_havok_linear_limit_input const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_add_angular_limits(s_havok_angular_limit_input const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_constrain_local_pivots(s_havok_joint_body_transform const *, s_havok_joint_body_transform const *, __m128 const *, __m128 const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
void __cdecl havok_solver_constrain_world_pivots(__m128 const *, __m128 const *, s_havok_constraint_row_input const *, s_havok_solver_output_cursors *);
#endif
