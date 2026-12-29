/* What the builders of joints and contacts write for the physics solver: rows and operations. A row is one direction in
   which two bodies act on each other. The solver measures how fast they move along it, and the row tells what an
   impulse along it does to them.
   Each row also has an error, a distance or an angle given as the velocity that would cover it in one iteration of the
   solver. It is how far the bodies are from where they should be. A row that keeps a limit holds the negative of what
   it measures instead, and a row of friction the error that the last step left.
   A stream of operations beside the rows tells the solver how to use them.
   Start with s_physlib_angular_jacobian_row and s_physlib_linear_jacobian_row for the two layouts.
   The functions that write the rows and operations of joints stand at the end. physlib_contact_build, declared in
   physlib_contact_row_builder.h, writes those of contacts. */

#ifndef PHYSLIB_SOLVER_ROWS_H
#define PHYSLIB_SOLVER_ROWS_H

#include <xmmintrin.h>
#include "layout_checks.h"

/* The kinds of a body's record. Fixed, keyframed, spherical and diagonal motions all write the first.
   The second ends the list. */
#define k_physlib_solver_body_kind 2
#define k_physlib_solver_body_end_kind 3

/* The builders' view of s_physlib_motion_output. Diagonal inertia uses body coordinates
   for angular velocity. Spherical and keyframed motions use world coordinates.
   Fixed motion clears the axes, velocities and inverse inertia and leaves uses_world_angular_axes unwritten.
   Either value of that flag gives the same result, because no impulse turns a fixed body. */
struct s_physlib_jacobian_body_input
{
	unsigned char kind;
	unsigned char unknown01[11]; /* No motion writes these bytes, and no builder reads them. */
	unsigned char uses_world_angular_axes; /* Set if a world axis can be used without turning it by the axes. */
	unsigned char padding_before_velocities[3];
	__m128 linear_velocity;
	__m128 angular_velocity;
	__m128 inverse_inertia; /* The fourth component is the inverse mass. */
	__m128 center;
	__m128 axes[3]; /* These turn a world direction into the coordinates of the angular velocity. */
};

/* The two bodies of a constraint, and the share of the simulation step that one iteration of the solver stands for. */
struct s_physlib_constraint_row_input
{
	s_physlib_jacobian_body_input const *a;
	s_physlib_jacobian_body_input const *b;
	float substep_time; /* In seconds. It turns the limit of a force into the limit of an impulse. */
	float inverse_substep_time; /* It turns a distance into the velocity that covers it in one iteration. */
};

/* Where the next row and the next operation go. A term is one of the vectors that rows are made of. The source counts
   the room for rows in the bytes of their terms. */
struct s_physlib_solver_output_cursors
{
	__m128 *terms;
	unsigned long *operations;
};

/* The sizes of the two kinds of rows, in vectors. */
#define k_physlib_angular_row_vectors 2
#define k_physlib_linear_row_vectors 3

/* The numbers of a row lie in the fourth components of its vectors. The records below tell what they mean. */
#define k_physlib_row_error_lane 3 /* of b in an angular row, of linear in a linear one */
#define k_physlib_row_mass_lane 3 /* of a in both */
#define k_physlib_row_own_factor_lane 3 /* of b in a linear row that is solved together with another */

/* A row that only turns the bodies. a holds the axis for body A and b holds the reversed axis for body B.
   Each uses the same coordinates as that body's angular velocity. When uses_world_angular_axes is set,
   the builder keeps the axis in world coordinates.
   The fourth component of a holds the row's mass: the impulse that changes the angular velocity along the row by one.
   It is a reciprocal with a small allowance in the denominator, so that bodies that nothing can turn have one, too.
   Angular limits halve this mass. Spin friction divides it by the contact radius.
   The fourth component of b holds the row's error: the negative alignment dot product, the negative limit
   measurement or the saved friction error, divided by the iteration time. */
struct s_physlib_angular_jacobian_row
{
	__m128 a;
	__m128 b;
};

/* A row along a world axis stored in linear. a and b tell how an impulse along it turns body A and body B.
   Each uses the same coordinates as that body's angular velocity, as in an angular row.
   The fourth components hold the row's error in linear, its mass in a and the reciprocal of the mass in b.
   When an impulse on one row affects another, the solver can take the rows together.
   Then b holds the factor for the row's own error and the operation holds the factor for
   the other row's error. The solver adds the two products before applying limits. */
struct s_physlib_linear_jacobian_row
{
	__m128 linear;
	__m128 a;
	__m128 b;
};

/* The stream of operations. The first word of an operation is its opcode. The low byte of that is the kind,
   the next the size in bytes, and the third tells which rows the operation uses. */
#define k_physlib_operation_size_byte 1
#define k_physlib_operation_rows_byte 2

/* The kinds. Nothing in the source writes the two bounded ones and the two that change the scales. */
#define _physlib_operation_end 0
#define _physlib_operation_header 1 /* names the two bodies and the first row of those that follow */
#define _physlib_operation_contact_normal 2 /* a contact, which only pushes the bodies apart */
#define _physlib_operation_contact_normal_pair 3 /* two contacts, solved together */
#define _physlib_operation_bounded_angular 4 /* turns the bodies with an impulse between two limits */
#define _physlib_operation_bounded_linear 5 /* moves the bodies with an impulse between two limits */
#define _physlib_operation_linear_friction 6
#define _physlib_operation_contact_friction 7 /* along both directions of the surface */
#define _physlib_operation_contact_friction_with_spin 8 /* and against turning around its normal */
#define _physlib_operation_angular_friction 9
#define _physlib_operation_angular_limits 10 /* keeps an angle between two limits */
#define _physlib_operation_linear_limits 11 /* limits signed displacement */
#define _physlib_operation_angular_correction 12 /* turns the bodies to make two axes perpendicular */
#define _physlib_operation_linear_correction 13 /* brings a distance to its place, in both directions */
#define _physlib_operation_callback 14 /* calls a function when the solver reaches this operation */
#define _physlib_operation_set_scales 15 /* other scales for the operations that follow */
#define _physlib_operation_restore_scales 16 /* the scales from before that */

/* The rows that an operation uses. */
#define _physlib_rows_end 0 /* none, and the stream ends */
#define _physlib_rows_header 1 /* none, and another header begins */
#define _physlib_rows_none 2
#define _physlib_rows_linear 3
#define _physlib_rows_angular 4
#define _physlib_rows_linear_pair 5
#define _physlib_rows_linear_pair_and_angular 6

/* Operation codes. 0x51407 has rows 5, size 0x14 bytes and kind 7.
   The callback opcode has no size. physlib_solver_append_callback adds it. Joints, contacts and
   the mass modifier share a six-word header. A callback can follow a contact directly. */
#define k_physlib_end_opcode 0x400
#define k_physlib_solver_header_opcode 0x11801
#define k_physlib_contact_normal_opcode 0x30402
#define k_physlib_contact_normal_pair_opcode 0x50803
#define k_physlib_linear_friction_opcode 0x30806
#define k_physlib_contact_friction_opcode 0x51407
#define k_physlib_contact_friction_with_spin_opcode 0x61808
#define k_physlib_angular_friction_opcode 0x40809
#define k_physlib_angular_limits_opcode 0x4100a
#define k_physlib_linear_limits_opcode 0x30c0b
#define k_physlib_angular_correction_opcode 0x4040c
#define k_physlib_linear_correction_opcode 0x3040d
#define k_physlib_callback_opcode 0x2000e

/* The sizes of the operations in bytes. A plain one is the first word alone. */
#define k_physlib_plain_operation_size 4
#define k_physlib_operation_header_size 24
#define k_physlib_normal_pair_operation_size 8
#define k_physlib_friction_limit_operation_size 8
#define k_physlib_linear_limit_operation_size 12
#define k_physlib_angular_limit_operation_size 16
#define k_physlib_contact_friction_operation_size 20
#define k_physlib_spin_friction_operation_size 24
#define k_physlib_bounded_impulse_operation_size 16
#define k_physlib_scales_operation_size 12

/* Friction of one row. maximum is the largest impulse of one iteration in either direction. */
struct s_physlib_friction_limit_operation
{
	unsigned long opcode;
	float maximum;
};

/* Limits of an angular row. The builder multiplies both limits and the measured value by the negative
   s_physlib_constraint_row_input::inverse_substep_time. This puts minimum at or above maximum.
   softness is the fraction of the error beyond a limit that one iteration corrects, in place of
   s_physlib_solver_step::error_scale. Despite the name, a larger value makes the limit harder. */
struct s_physlib_angular_limit_operation
{
	unsigned long opcode;
	float minimum;
	float maximum;
	float softness;
};

/* Limits the projection of A minus B along the axis. The limits and displacement
   use the same negative scale as angular limits. The step sets the fraction to correct. */
struct s_physlib_linear_limit_operation
{
	unsigned long opcode;
	float minimum;
	float maximum;
};

/* Two contacts whose rows are solved together. coupling is the factor of the other row's error
   in the impulse on either row. */
struct s_physlib_normal_pair_operation
{
	unsigned long opcode;
	float coupling;
};

/* Friction of all contacts between two bodies. They share this one operation, which has its own results.
   maximum limits the combined impulse. Only spin friction includes radius,
   the cached mean distance from the contact center. */
struct s_physlib_contact_friction_operation
{
	unsigned long opcode;
	void *results;
	float coupling;
	float maximum;
	long result_stride;
	float radius;
};

/* The impulse of one iteration stays between minimum and maximum. Nothing in the source writes this operation.
   The solver steps over the fourth word without reading it, so its purpose is unknown. */
struct s_physlib_bounded_impulse_operation
{
	unsigned long opcode;
	float maximum;
	float minimum;
	unsigned long unknown0c;
};

/* Other scales in the place of the step's own, for the operations that follow. */
struct s_physlib_scales_operation
{
	unsigned long opcode;
	float error_scale;
	float velocity_scale;
};

/* Calls function when the solver reaches the operation, with pointers to the next row and to data.
   The caller supplies the data size in bytes, at most 247 after the eight-byte prefix. */
struct s_physlib_callback_operation
{
	unsigned long opcode;
	void *function;
	unsigned long data[1];
};

/* The bodies turn around axis until direction_a, which is fixed to body A, and direction_b, which is fixed to body B,
   stand at a right angle. */
struct s_physlib_angular_alignment_input
{
	__m128 direction_a;
	__m128 direction_b;
	__m128 axis;
};

/* The row keeps measured, which tells how far the bodies are turned around axis now, between minimum and maximum.
   A hinge measures the angle in radians. A ragdoll uses a cosine for its cone limit,
   a sine for its plane limits and an angle in radians for its twist limits. */
struct s_physlib_angular_limit_input
{
	__m128 axis;
	float minimum;
	float maximum;
	float measured;
};

/* The saved solver result of one row, initially zero: the sum of its impulses and the error that is left.
   Friction rows start from the error in the slot that the caller supplies.
   A ragdoll reads from slot 6 even when skipped swing limits move the results earlier. */
struct s_physlib_friction_axis_result
{
	float impulse;
	float error;
};

/* Friction resists turning around each of count axes, using the saved error in that axis's entry of axis_results.
   Every axis has the same impulse limit per iteration, friction_limit times substep_time. */
struct s_physlib_angular_friction_input
{
	__m128 const *axes;
	s_physlib_friction_axis_result const *axis_results;
	float friction_limit;
	long count;
};

/* Friction resists sliding along axis at point using the saved error in result.
   The impulse limit per iteration is friction_limit times substep_time. */
struct s_physlib_linear_friction_input
{
	__m128 point;
	__m128 axis;
	float friction_limit;
	s_physlib_friction_axis_result const *result;
};

/* A point on each body and the world axis along which the row measures the distance between them. */
struct s_physlib_linear_axis_input
{
	__m128 point_a;
	__m128 point_b;
	__m128 axis;
};

/* The row keeps the displacement of point_a from point_b along the axis between minimum and maximum. */
struct s_physlib_linear_limit_input : s_physlib_linear_axis_input
{
	float minimum;
	float maximum;
};

/* Turns and moves a point from a body's own coordinates to world coordinates. */
struct s_physlib_joint_body_transform
{
	__m128 rotation[3];
	__m128 translation;
};

CHECK_OFFSET(s_physlib_jacobian_body_input, inverse_inertia, 0x30);
CHECK_OFFSET(s_physlib_jacobian_body_input, axes, 0x50);
CHECK_SIZE(s_physlib_jacobian_body_input, 0x80);
CHECK_SIZE(s_physlib_angular_jacobian_row, 0x20);
CHECK_SIZE(s_physlib_linear_jacobian_row, 0x30);
CHECK_SIZE(s_physlib_friction_limit_operation, k_physlib_friction_limit_operation_size);
CHECK_SIZE(s_physlib_angular_limit_operation, k_physlib_angular_limit_operation_size);
CHECK_SIZE(s_physlib_linear_limit_operation, k_physlib_linear_limit_operation_size);
CHECK_SIZE(s_physlib_normal_pair_operation, k_physlib_normal_pair_operation_size);
CHECK_OFFSET(s_physlib_contact_friction_operation, radius, k_physlib_contact_friction_operation_size);
CHECK_SIZE(s_physlib_contact_friction_operation, k_physlib_spin_friction_operation_size);
CHECK_SIZE(s_physlib_bounded_impulse_operation, k_physlib_bounded_impulse_operation_size);
CHECK_SIZE(s_physlib_scales_operation, k_physlib_scales_operation_size);
CHECK_OFFSET(s_physlib_callback_operation, data, 8);

/* The builders. Each writes rows at output->terms and operations at output->operations, then advances both pointers.
   pair has the two bodies and the times of one iteration. */

/* Write one row that turns the bodies until the two directions stand at a right angle. */
void __cdecl physlib_solver_add_angular_correction(s_physlib_angular_alignment_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write one angular friction row and one operation for each axis. Each operation uses the same friction limit. */
void __cdecl physlib_solver_add_angular_friction(s_physlib_angular_friction_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write one row that resists sliding along an axis at a point that both bodies share. */
void __cdecl physlib_solver_add_linear_friction(s_physlib_linear_friction_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write one row to close the gap along the axis. Springs substitute a rest-length correction. */
void __cdecl physlib_solver_add_linear_correction(s_physlib_linear_axis_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write one row that limits the signed displacement of point A from point B along the axis. */
void __cdecl physlib_solver_add_linear_limits(s_physlib_linear_limit_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write one row that limits rotation around the axis using angles, sines or cosines. */
void __cdecl physlib_solver_add_angular_limits(s_physlib_angular_limit_input const *input,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write three rows along the world axes to hold two pivots together.
   Each pivot is given in its own body's coordinates. */
void __cdecl physlib_solver_constrain_local_pivots(s_physlib_joint_body_transform const *transform_a,
	s_physlib_joint_body_transform const *transform_b, __m128 const *pivot_a, __m128 const *pivot_b,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

/* Write three rows along the world axes to hold two pivots together. Both pivots are in world coordinates. */
void __cdecl physlib_solver_constrain_world_pivots(__m128 const *point_a, __m128 const *point_b,
	s_physlib_constraint_row_input const *pair, s_physlib_solver_output_cursors *output);

#endif
