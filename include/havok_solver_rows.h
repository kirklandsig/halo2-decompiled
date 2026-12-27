/* The joint and contact builders describe each constraint to the physics solver as a set of rows.
   Each row describes one direction in which two bodies act on each other. The solver uses the row
   and the bodies' velocities to find how fast they move relative to each other along that direction.
   The row also describes how an impulse changes their motion and how far they are from where they
   should be. The builders write a stream of operations that tells the solver how to use the rows.
   Start with s_havok_angular_jacobian_row and s_havok_linear_jacobian_row for the two row layouts.
   The operation codes and records follow them. The declarations at the end show which rows each joint
   builder writes. */

#ifndef HAVOK_SOLVER_ROWS_H
#define HAVOK_SOLVER_ROWS_H

#include <xmmintrin.h>
#include "layout_checks.h"

/* The kinds of a body's record. Fixed, keyframed, spherical and diagonal motions all write the first.
   The second ends the list. */
#define k_havok_solver_body_kind 2
#define k_havok_solver_body_end_kind 3

/* What a body's motion wrote for the solver (s_havok_motion_output), as the builders read it. The axes turn a
   vector of the world into the body's own coordinates. */
struct s_havok_jacobian_body_input
{
	unsigned char kind;
	unsigned char metadata[11];
	unsigned char axes_already_local; /* Set when an axis can be used without turning it by the axes. */
	unsigned char padding_before_velocities[3];
	__m128 linear_velocity;
	__m128 angular_velocity;
	__m128 inverse_inertia; /* The fourth component is the inverse mass. */
	__m128 center;
	__m128 axes[3];
};

/* The two bodies of a constraint, and the share of the simulation step that one iteration of the solver stands for. */
struct s_havok_constraint_row_input
{
	s_havok_jacobian_body_input const *a;
	s_havok_jacobian_body_input const *b;
	float substep_time; /* In seconds. It turns the limit of a force into the limit of an impulse. */
	float error_scale; /* One divided by substep_time. It turns a distance into the velocity that covers it. */
};

/* Where the next row and the next operation go. A term is one of the vectors that rows are made of. The source counts
   the room for rows in the bytes of their terms. */
struct s_havok_solver_output_cursors
{
	__m128 *terms;
	unsigned long *operations;
};

/* The sizes of the two kinds of rows, in vectors. */
#define k_havok_angular_row_vectors 2
#define k_havok_linear_row_vectors 3

/* The numbers of a row lie in the fourth components of its vectors. The records below tell what they mean. */
#define k_havok_row_error_lane 3 /* of b in an angular row, of linear in a linear one */
#define k_havok_row_mass_lane 3 /* of a in both */
#define k_havok_row_own_factor_lane 3 /* of b in a linear row that is solved together with another */

/* A row that only turns the bodies. a holds the axis for body A and b holds the reversed axis for body B.
   Each uses the same coordinates as that body's angular velocity. When axes_already_local is set,
   the builder keeps the axis in world coordinates.
   The fourth component of a usually holds the row's mass, the impulse that changes the velocity along the
   row by one. Angular limits use half that mass. Friction against spin at a contact divides it by the contact radius.
   The fourth component of b holds the error as the velocity that would make up for it in one iteration. */
struct s_havok_angular_jacobian_row
{
	__m128 a;
	__m128 b;
};

/* A row along a world axis stored in linear. a and b tell how an impulse along it turns body A and body B.
   Each uses the same coordinates as that body's angular velocity, as in an angular row.
   The fourth component of linear is the row's error and that of a its mass, both as above.
   The fourth component of b is one divided by the mass.
   When the solver takes two rows together, an impulse on one also changes the velocity along the other, so each
   impulse depends on both errors. The fourth component of b is then the factor of the row's own error, and the
   operation holds the factor of the other row's error. The impulse is the sum of the two products. */
struct s_havok_linear_jacobian_row
{
	__m128 linear;
	__m128 a;
	__m128 b;
};

/* The stream of operations. The first word of an operation is its opcode. The low byte of that is the kind, the next the
   size in bytes, and the third tells which rows the operation uses. */
#define k_havok_operation_size_byte 1
#define k_havok_operation_rows_byte 2

/* The kinds. Nothing in the source writes the two bounded ones and the two that change the scales. */
#define _havok_operation_end 0
#define _havok_operation_header 1 /* names the two bodies and the first row of those that follow */
#define _havok_operation_contact_normal 2 /* a contact, which only pushes the bodies apart */
#define _havok_operation_contact_normal_pair 3 /* two contacts, solved together */
#define _havok_operation_bounded_angular 4 /* turns the bodies with an impulse between two limits */
#define _havok_operation_bounded_linear 5 /* moves the bodies with an impulse between two limits */
#define _havok_operation_linear_friction 6
#define _havok_operation_contact_friction 7 /* along both directions of the surface */
#define _havok_operation_contact_friction_with_spin 8 /* and against turning around its normal */
#define _havok_operation_angular_friction 9
#define _havok_operation_angular_limits 10 /* keeps an angle between two limits */
#define _havok_operation_linear_limits 11 /* keeps a distance between two limits */
#define _havok_operation_angular_correction 12 /* brings an angle to its place, in both directions */
#define _havok_operation_linear_correction 13 /* brings a distance to its place, in both directions */
#define _havok_operation_callback 14 /* calls a function when the solver reaches this operation */
#define _havok_operation_set_scales 15 /* other scales for the operations that follow */
#define _havok_operation_restore_scales 16 /* the scales from before that */

/* The rows that an operation uses. */
#define _havok_rows_end 0 /* none, and the stream ends */
#define _havok_rows_header 1 /* none, and another header begins */
#define _havok_rows_none 2
#define _havok_rows_linear 3
#define _havok_rows_angular 4
#define _havok_rows_linear_pair 5
#define _havok_rows_linear_pair_and_angular 6

/* The first words that the builders write. 0x51407 has rows 5, a size of 0x14 bytes and kind 7. The size of a callback
   is added when it is written. Joint, contact and modifier operations start with the same six-word header. */
#define k_havok_end_opcode 0x400
#define k_havok_solver_header_opcode 0x11801
#define k_havok_contact_normal_opcode 0x30402
#define k_havok_contact_normal_pair_opcode 0x50803
#define k_havok_linear_friction_opcode 0x30806
#define k_havok_contact_friction_opcode 0x51407
#define k_havok_contact_friction_with_spin_opcode 0x61808
#define k_havok_angular_friction_opcode 0x40809
#define k_havok_angular_limits_opcode 0x4100a
#define k_havok_linear_limits_opcode 0x30c0b
#define k_havok_angular_correction_opcode 0x4040c
#define k_havok_linear_correction_opcode 0x3040d
#define k_havok_callback_opcode 0x2000e

/* The sizes of the operations in bytes. A plain one is the first word alone. */
#define k_havok_plain_operation_size 4
#define k_havok_operation_header_size 24
#define k_havok_normal_pair_operation_size 8
#define k_havok_friction_limit_operation_size 8
#define k_havok_linear_limit_operation_size 12
#define k_havok_angular_limit_operation_size 16
#define k_havok_contact_friction_operation_size 20
#define k_havok_spin_friction_operation_size 24
#define k_havok_bounded_impulse_operation_size 16
#define k_havok_scales_operation_size 12

/* Friction of one row. value is the largest impulse of one iteration in either direction. */
struct s_havok_friction_limit_operation
{
	unsigned long opcode;
	float value;
};

/* minimum and maximum are the errors at the two ends of the range. The builder multiplies both limits
   and the current value by the negative reciprocal of the iteration time. This reverses their order,
   so minimum is the greater number. The reciprocal comes from s_havok_constraint_row_input::error_scale.
   softness replaces the fraction of the error that the solver corrects in one iteration
   (s_havok_solver_step::error_scale in havok_solver_dispatch.h). */
struct s_havok_angular_limit_operation
{
	unsigned long opcode;
	float minimum;
	float maximum;
	float softness;
};

/* The same for the range of a distance, with the step's error_scale. */
struct s_havok_linear_limit_operation
{
	unsigned long opcode;
	float minimum;
	float maximum;
};

/* coupling is the factor of the other row's error in the impulse on either row of a pair. */
struct s_havok_normal_pair_operation
{
	unsigned long opcode;
	float coupling;
};

/* Friction of the contacts of two bodies. It has a place of its own for its results. maximum is the largest impulse of
   all its rows together. radius, the mean distance of the contacts from their middle, is there only with spin. */
struct s_havok_contact_friction_operation
{
	unsigned long opcode;
	void *results;
	float coupling;
	float maximum;
	long result_stride;
	float radius;
};

/* The impulse of one iteration stays between minimum and maximum. */
struct s_havok_bounded_impulse_operation
{
	unsigned long opcode;
	float maximum;
	float minimum;
	unsigned long unknown0c;
};

/* Other scales in the place of the step's own, for the operations that follow. */
struct s_havok_scales_operation
{
	unsigned long opcode;
	float error_scale;
	float velocity_scale;
};

/* The function gets the address of the next row and that of data, which is as long as the function needs it. */
struct s_havok_callback_operation
{
	unsigned long opcode;
	void *function;
	unsigned long data[1];
};

/* The bodies turn around axis until error_a and error_b stand at a right angle. */
struct s_havok_angular_alignment_input
{
	__m128 error_a;
	__m128 error_b;
	__m128 axis;
};

/* The row limits rotation around axis. error holds the current value in the same measure as minimum
   and maximum. A hinge uses the angle in radians. A ragdoll uses a cosine for its cone limit,
   a sine for its plane limits and an angle in radians for its twist limits. */
struct s_havok_angular_limit_input
{
	__m128 axis;
	float minimum;
	float maximum;
	float error;
};

/* What the solver left for a row at the end of the last step (s_havok_solver_result). */
struct s_havok_friction_axis_result
{
	float impulse;
	float error;
};

struct s_havok_angular_friction_input
{
	__m128 const *axes;
	s_havok_friction_axis_result const *values;
	float friction_limit;
	long count;
};

/* Friction resists sliding along axis at point, up to friction_limit. result is what the last step left. */
struct s_havok_linear_friction_input
{
	__m128 point;
	__m128 axis;
	float friction_limit;
	s_havok_friction_axis_result const *result;
};

struct s_havok_linear_axis_input
{
	__m128 point_a;
	__m128 point_b;
	__m128 axis;
};

struct s_havok_linear_limit_input : s_havok_linear_axis_input
{
	float minimum;
	float maximum;
};

struct s_havok_joint_body_transform
{
	__m128 rotation[3];
	__m128 translation;
};

CHECK_OFFSET(s_havok_jacobian_body_input, inverse_inertia, 0x30);
CHECK_OFFSET(s_havok_jacobian_body_input, axes, 0x50);
CHECK_SIZE(s_havok_jacobian_body_input, 0x80);
CHECK_SIZE(s_havok_angular_jacobian_row, 0x20);
CHECK_SIZE(s_havok_linear_jacobian_row, 0x30);
CHECK_SIZE(s_havok_friction_limit_operation, k_havok_friction_limit_operation_size);
CHECK_SIZE(s_havok_angular_limit_operation, k_havok_angular_limit_operation_size);
CHECK_SIZE(s_havok_linear_limit_operation, k_havok_linear_limit_operation_size);
CHECK_SIZE(s_havok_normal_pair_operation, k_havok_normal_pair_operation_size);
CHECK_OFFSET(s_havok_contact_friction_operation, radius, k_havok_contact_friction_operation_size);
CHECK_SIZE(s_havok_contact_friction_operation, k_havok_spin_friction_operation_size);
CHECK_SIZE(s_havok_bounded_impulse_operation, k_havok_bounded_impulse_operation_size);
CHECK_SIZE(s_havok_scales_operation, k_havok_scales_operation_size);
CHECK_OFFSET(s_havok_callback_operation, data, 8);

/* Each builder writes its rows at output->terms and its operation at output->operations, and moves both on. */

/* Write one row that turns the bodies until the two error vectors stand at a right angle. */
void __cdecl havok_solver_add_angular_correction(s_havok_angular_alignment_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write one angular friction row and one operation for each axis. Each operation uses the same friction limit. */
void __cdecl havok_solver_add_angular_friction(s_havok_angular_friction_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write one row that resists sliding along an axis at a point that both bodies share. */
void __cdecl havok_solver_add_linear_friction(s_havok_linear_friction_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write one row that closes the distance between the two points along the axis. */
void __cdecl havok_solver_add_linear_correction(s_havok_linear_axis_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write one row that keeps the distance between the two points along the axis within the limits. */
void __cdecl havok_solver_add_linear_limits(s_havok_linear_limit_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write one row that keeps the angle around the axis within the limits. */
void __cdecl havok_solver_add_angular_limits(s_havok_angular_limit_input const *input,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write three rows along the world axes to hold two pivots together.
   Each pivot is given in its own body's coordinates. */
void __cdecl havok_solver_constrain_local_pivots(s_havok_joint_body_transform const *transform_a,
	s_havok_joint_body_transform const *transform_b, __m128 const *pivot_a, __m128 const *pivot_b,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

/* Write three rows along the world axes to hold two pivots together. Both pivots are in world coordinates. */
void __cdecl havok_solver_constrain_world_pivots(__m128 const *point_a, __m128 const *point_b,
	s_havok_constraint_row_input const *pair, s_havok_solver_output_cursors *output);

#endif
