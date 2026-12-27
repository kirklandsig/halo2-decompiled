/* Joints and contacts write rows for the physics solver, one per direction of force or torque.
   The joint frames, starting at s_havok_hinge_frames, give the pivots and axes in each body.
   A joint header identifies the two bodies, the first row and the space for the results.
   Contact modifiers can also schedule callbacks. */

#ifndef HAVOK_CONSTRAINT_BUILDERS_H
#define HAVOK_CONSTRAINT_BUILDERS_H

#include "havok_joint_types.h"
#include "havok_solver_rows.h"
#include "havok_solver_operation_writers.h"
#include "havok_components.h"

#include "havok_query_transform.h"

/* Three columns hold a rotation or an inertia tensor. */
struct s_havok_rotation_matrix
{
	hkRotation columns;
	/* Stores left times right in this matrix. The destination must be separate from left. */
	void havok_rotation_multiply(hkRotation const *left, hkRotation const *right);
	void havok_rotation_multiply_by_transpose(hkRotation const *left, hkRotation const *right);
	/* Expresses the tensor in the new frame by computing R * M * R^T. */
	void havok_tensor_turn_by_rotation(hkRotation const *rotation);
};
CHECK_SIZE(s_havok_rotation_matrix, 0x30);

/* The builder uses c_query_transform at motion offset 0x80. s_havok_joint_body_view
   in havok_joint_solver.h reads the same transform as vector columns. */
struct s_havok_constraint_body_view
{
	unsigned char unknown00[8];
	void *world;
	unsigned char unknown0c[0x3c - 0xc];
	unsigned char *motion;
	__forceinline c_query_transform const *transform() const
	{
		return (c_query_transform const *)(motion + (long)offsetof(c_havok_body_motion_state, m_transform));
	}
};

/* Replaces a linear row's correction with the spring's rest length minus its measured length,
   multiplied by the solver's error scale. rows_back is 1 for the last row written. */
void __cdecl havok_solver_set_spring_error(float length_error, __m128 const *solver_input,
	s_havok_joint_operation_cursors const *output, long rows_back);

/* Starts an operation for both bodies with no result destination. */
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *pair,
	s_havok_contact_operation_cursors *output);

/* Reserves payload_bytes after the eight-byte callback header and returns their address. input is unused. */
void *__cdecl havok_solver_append_callback(t_havok_solver_callback callback, long payload_bytes,
	void const *input, s_havok_contact_operation_cursors *output);

static __forceinline c_query_transform const *havok_constraint_get_body_transform(void const *body)
{
	return ((s_havok_constraint_body_view const *)body)->transform();
}

/* Each description of a joint takes the two bodies and the joint's frame in each of them. */
struct s_havok_hinge_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_b;
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;

	void havok_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axle_a, __m128 const *axle_b);
};

struct s_havok_limited_hinge_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_a;
	__m128 axle_b;
	__m128 perpendicular_a;
	__m128 reference_a;
	__m128 reference_b;

	void havok_limited_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axle_a,
		__m128 const *axle_b, __m128 const *reference_a, __m128 const *reference_b);
};

struct s_havok_ragdoll_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 plane_axis_a;
	__m128 plane_axis_b;
	__m128 twist_axis_a;
	__m128 twist_axis_b;

	void havok_ragdoll_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *plane_axis_a,
		__m128 const *plane_axis_b, __m128 const *twist_axis_a, __m128 const *twist_axis_b);
};

struct s_havok_prismatic_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axis_a;
	__m128 axis_b;
	__m128 perpendicular_b;
	s_havok_rotation_matrix relative_rotation;

	void havok_prismatic_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axis_a,
		__m128 const *axis_b, __m128 const *perpendicular_a, __m128 const *perpendicular_b);
};

/* This view of s_havok_spring_description uses the rigid bodies to transform the pivots. */
struct s_havok_spring_anchors
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	real rest_length;

	void havok_spring_anchors_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *anchor_a, __m128 const *anchor_b);
};

#endif
