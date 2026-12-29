/* Joints and contacts write rows for the physics solver, one per direction of force or torque.
   s_physlib_rotation_matrix multiplies rotations and expresses an inertia tensor in a new frame.
   The joint frames, starting at s_physlib_hinge_frames, give the pivots and axes in each body.
   Each is a view of the start of a joint description in physlib_constraint_types.h or
   physlib_joint_types.h, and its initialize function fills in that part. The hinge keeps two
   directions perpendicular to A's axle instead of the axle.
   A joint header identifies the two bodies, the first row and the space for the results.
   Contact modifiers can also schedule callbacks. */

#ifndef PHYSLIB_CONSTRAINT_BUILDERS_H
#define PHYSLIB_CONSTRAINT_BUILDERS_H

#include "physlib_joint_types.h"
#include "physlib_solver_rows.h"
#include "physlib_solver_operation_writers.h"
#include "physlib_components.h"

#include "physlib_query_transform.h"

/* Three columns hold a rotation or an inertia tensor. */
struct s_physlib_rotation_matrix
{
	s_physlib_rotation columns;
	/* Stores left times right in this matrix. The second function transposes right first.
	   Both functions require a destination separate from left. */
	void physlib_rotation_multiply(s_physlib_rotation const *left, s_physlib_rotation const *right);
	void physlib_rotation_multiply_by_transpose(s_physlib_rotation const *left, s_physlib_rotation const *right);
	/* Expresses the tensor in the new frame by computing R * M * R^T. */
	void physlib_tensor_turn_by_rotation(s_physlib_rotation const *rotation);
};
CHECK_SIZE(s_physlib_rotation_matrix, 0x30);

/* The builders read a rigid body's world pose as three axes and an origin.
   The hinge and ragdoll solvers use s_physlib_joint_body_view for the same columns. */
struct s_physlib_constraint_body_view : c_physlib_rigid_body_view
{
	__forceinline c_query_transform const *transform() const
	{
		return (c_query_transform const *)&m_motion->m_transform;
	}
};

/* Replaces a linear row's correction with the spring's rest length minus its measured length,
   multiplied by inverse_substep_time to turn distance into speed. solver_input points to
   s_physlib_constraint_row_input. rows_back is 1 for the last row written. */
void __cdecl physlib_solver_set_spring_error(float missing_length, __m128 const *solver_input,
	s_physlib_joint_operation_cursors const *output, long rows_back);

/* Starts a contact modifier, such as one that changes the masses of the bodies for their contacts.
   Writes a joint header with both bodies and the next row but no result destination, and moves
   the operation cursor past it. */
void __cdecl physlib_solver_begin_contact_modifier(s_physlib_contact_modifier_pair const *pair,
	s_physlib_contact_operation_cursors *output);

/* Schedules a callback for the solver and returns space for the caller to fill in its arguments.
   The eight-byte header and payload_bytes together must fit in 255 bytes. unused_input is ignored. */
void *__cdecl physlib_solver_append_callback(t_physlib_solver_callback callback, long payload_bytes,
	void const *unused_input, s_physlib_contact_operation_cursors *output);

/* Returns the world pose of either body of a joint. */
static __forceinline c_query_transform const *physlib_constraint_get_body_transform(void const *body)
{
	return ((s_physlib_constraint_body_view const *)body)->transform();
}

/* The start of s_physlib_hinge_description. B keeps its axle. For A, two directions perpendicular to its axle
   stand in its place. */
struct s_physlib_hinge_frames
{
	c_physlib_rigid_body_view *body_a;
	c_physlib_rigid_body_view *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_b;
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;

	void physlib_hinge_frames_initialize(c_physlib_rigid_body_view *first_body, c_physlib_rigid_body_view *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axle_a, __m128 const *axle_b);
};

/* The start of s_physlib_limited_hinge_description. It keeps both axles. The angle of the hinge, which has limits,
   is measured between the reference directions. perpendicular_a is at right angles to A's axle and reference. */
struct s_physlib_limited_hinge_frames
{
	c_physlib_rigid_body_view *body_a;
	c_physlib_rigid_body_view *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_a;
	__m128 axle_b;
	__m128 perpendicular_a;
	__m128 reference_a;
	__m128 reference_b;

	void physlib_limited_hinge_frames_initialize(c_physlib_rigid_body_view *first_body,
		c_physlib_rigid_body_view *second_body, __m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axle_a,
		__m128 const *axle_b, __m128 const *reference_a, __m128 const *reference_b);
};

/* The start of s_physlib_ragdoll_description. The angle between the twist axes is the swing of the joint, and the
   turn between the plane axes is its twist. */
struct s_physlib_ragdoll_frames
{
	c_physlib_rigid_body_view *body_a;
	c_physlib_rigid_body_view *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 plane_axis_a;
	__m128 plane_axis_b;
	__m128 twist_axis_a;
	__m128 twist_axis_b;

	void physlib_ragdoll_frames_initialize(c_physlib_rigid_body_view *first_body,
		c_physlib_rigid_body_view *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *plane_axis_a,
		__m128 const *plane_axis_b, __m128 const *twist_axis_a, __m128 const *twist_axis_b);
};

/* The start of s_physlib_prismatic_description, a slider. axis_a and axis_b are its direction of travel in each
   body. Together with a second direction in each body, perpendicular to the first, they give relative_rotation,
   the orientation of B relative to A that the slider holds. */
struct s_physlib_prismatic_frames
{
	c_physlib_rigid_body_view *body_a;
	c_physlib_rigid_body_view *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axis_a;
	__m128 axis_b;
	__m128 perpendicular_b;
	s_physlib_rotation_matrix relative_rotation;

	void physlib_prismatic_frames_initialize(c_physlib_rigid_body_view *first_body,
		c_physlib_rigid_body_view *second_body, __m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axis_a,
		__m128 const *axis_b, __m128 const *perpendicular_a, __m128 const *perpendicular_b);
};

/* Initializes the spring's rest length to the distance between its anchors in world space.
   This view of s_physlib_spring_description uses the rigid bodies to transform the pivots. */
struct s_physlib_spring_anchors
{
	c_physlib_rigid_body_view *body_a;
	c_physlib_rigid_body_view *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	real rest_length;

	void physlib_spring_anchors_initialize(c_physlib_rigid_body_view *first_body,
		c_physlib_rigid_body_view *second_body, __m128 const *anchor_a, __m128 const *anchor_b);
};

#endif
