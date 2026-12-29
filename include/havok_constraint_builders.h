/* Joints and contacts write rows for the physics solver, one per direction of force or torque.
   s_havok_rotation_matrix multiplies rotations and expresses an inertia tensor in a new frame.
   The joint frames, starting at s_havok_hinge_frames, give the pivots and axes in each body.
   Each is a view of the start of a joint description in havok_constraint_types.h or
   havok_joint_types.h, and its initialize function fills in that part. The hinge keeps two
   directions perpendicular to A's axle instead of the axle.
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
	/* Stores left times right in this matrix. The second function transposes right first.
	   Both functions require a destination separate from left. */
	void havok_rotation_multiply(hkRotation const *left, hkRotation const *right);
	void havok_rotation_multiply_by_transpose(hkRotation const *left, hkRotation const *right);
	/* Expresses the tensor in the new frame by computing R * M * R^T. */
	void havok_tensor_turn_by_rotation(hkRotation const *rotation);
};
CHECK_SIZE(s_havok_rotation_matrix, 0x30);

/* The builders read a rigid body's world pose as three axes and an origin.
   The hinge and ragdoll solvers use s_havok_joint_body_view for the same columns. */
struct s_havok_constraint_body_view : hkRigidBody
{
	__forceinline c_query_transform const *transform() const
	{
		return (c_query_transform const *)&m_motion->m_transform;
	}
};

/* Replaces a linear row's correction with the spring's rest length minus its measured length,
   multiplied by inverse_substep_time to turn distance into speed. solver_input points to
   s_havok_constraint_row_input. rows_back is 1 for the last row written. */
void __cdecl havok_solver_set_spring_error(float missing_length, __m128 const *solver_input,
	s_havok_joint_operation_cursors const *output, long rows_back);

/* Starts a contact modifier, such as one that changes the masses of the bodies for their contacts.
   Writes a joint header with both bodies and the next row but no result destination, and moves
   the operation cursor past it. */
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *pair,
	s_havok_contact_operation_cursors *output);

/* Schedules a callback for the solver and returns space for the caller to fill in its arguments.
   The eight-byte header and payload_bytes together must fit in 255 bytes. unused_input is ignored. */
void *__cdecl havok_solver_append_callback(t_havok_solver_callback callback, long payload_bytes,
	void const *unused_input, s_havok_contact_operation_cursors *output);

/* Returns the world pose of either body of a joint. */
static __forceinline c_query_transform const *havok_constraint_get_body_transform(void const *body)
{
	return ((s_havok_constraint_body_view const *)body)->transform();
}

/* The start of s_havok_hinge_description. B keeps its axle. For A, two directions perpendicular to its axle
   stand in its place. */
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

/* The start of s_havok_limited_hinge_description. It keeps both axles. The angle of the hinge, which has limits,
   is measured between the reference directions. perpendicular_a is at right angles to A's axle and reference. */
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

/* The start of s_havok_ragdoll_description. The angle between the twist axes is the swing of the joint, and the
   turn between the plane axes is its twist. */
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

/* The start of s_havok_prismatic_description, a slider. axis_a and axis_b are its direction of travel in each
   body. Together with a second direction in each body, perpendicular to the first, they give relative_rotation,
   the orientation of B relative to A that the slider holds. */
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

/* Initializes the spring's rest length to the distance between its anchors in world space.
   This view of s_havok_spring_description uses the rigid bodies to transform the pivots. */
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
