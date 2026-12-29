/* The game builds ball and socket joints, springs and sliders from body-local pivots and axes.
   Each joint keeps its solver results. Importing a description changes settings but keeps the two bodies. */

#ifndef PHYSLIB_JOINT_TYPES_H
#define PHYSLIB_JOINT_TYPES_H
#include "physlib_contact_row_builder.h"

enum
{
	_physlib_joint_kind_ball_socket = 0,
	_physlib_joint_kind_prismatic = 6,
	_physlib_joint_kind_spring = 8,

	k_physlib_ball_socket_results = 3,
	k_physlib_spring_results = 1,
	k_physlib_prismatic_results = 7
};

/* A spring description starts with zero pivots and zero rest length. s_physlib_spring_anchors in
   physlib_constraint_builders.h is a view of the same record with typed body pointers. It sets
   rest_length to the distance between the pivots in world space. */
struct s_physlib_spring_description : s_physlib_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	float rest_length; /* Rest length in world units. */
	s_physlib_spring_description();
};

/* The component supplies one pivot in each body. Both default to the origin. */
struct s_physlib_ball_socket_description : s_physlib_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	s_physlib_ball_socket_description();
};

/* A slider (prismatic joint) description defaults to an identity relative rotation, zero axes,
   travel from -FLT_MAX to FLT_MAX and no friction. The game uses axis_a and axis_b to build the
   relative rotation. */
struct s_physlib_prismatic_description : s_physlib_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axis_a;
	__m128 axis_b; /* Direction of travel in body B. */
	__m128 perpendicular_b;
	__m128 relative_rotation[k_physlib_matrix_columns]; /* Target orientation of B relative to A. */
	float minimum; /* Lower travel limit along axis_b, in world units. */
	float maximum; /* Upper travel limit in world units. */
	float friction; /* Only positive values add a friction row. */
	s_physlib_prismatic_description();
};

/* A ball and socket joint holds the two pivots together and leaves the bodies free to turn.
   Like the other joints, it reserves one result per solver row. It always passes its
   validity check, regardless of the pivot positions. */
class c_physlib_ball_socket : public c_physlib_rigid_constraint
{
public:
	c_physlib_ball_socket(s_physlib_ball_socket_description const *description);
	__m128 pivot_a;
	__m128 pivot_b;
	s_physlib_solver_result results[k_physlib_ball_socket_results];

	virtual void *get_type_descriptor();
	virtual s_physlib_solver_result *runtime();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	virtual long result_count() const { return k_physlib_ball_socket_results; }
	virtual s_physlib_bool_result valid() const { return true; }
	virtual long kind() const { return _physlib_joint_kind_ball_socket; }
	void export_description(s_physlib_ball_socket_description *description) const;
	void import_description(s_physlib_ball_socket_description const *description);
	virtual void info(s_physlib_constraint_info *output) const;
};

/* A spring uses one solver row along the line between the pivots. Validation requires positive rest length. */
class c_physlib_spring : public c_physlib_rigid_constraint
{
public:
	c_physlib_spring(s_physlib_spring_description const *description);
	__m128 pivot_a;
	__m128 pivot_b;
	float rest_length; /* Rest length in world units. */
	s_physlib_solver_result results[k_physlib_spring_results];

	virtual void *get_type_descriptor();
	virtual s_physlib_solver_result *runtime();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	virtual long result_count() const { return k_physlib_spring_results; }
	virtual s_physlib_bool_result valid() const;
	virtual long kind() const { return _physlib_joint_kind_spring; }
	void export_description(s_physlib_spring_description *description) const;
	void import_description(s_physlib_spring_description const *description);
	virtual void info(s_physlib_constraint_info *output) const;
};

/* A slider holds the relative orientation. It corrects motion along perpendicular_b and along the
   cross product of axis_b and perpendicular_b. Travel limits and friction act along axis_b. */
class c_physlib_prismatic : public c_physlib_rigid_constraint
{
public:
	c_physlib_prismatic(s_physlib_prismatic_description const *description);
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axis_a;
	__m128 axis_b; /* Direction of travel in body B. */
	__m128 perpendicular_b;
	__m128 relative_rotation[k_physlib_matrix_columns]; /* Target orientation of B relative to A. */
	float minimum; /* Lower travel limit along axis_b, in world units. */
	float maximum; /* Upper travel limit in world units. */
	float friction; /* Only positive values add a friction row. */
	s_physlib_solver_result results[k_physlib_prismatic_results];

	virtual void *get_type_descriptor();
	virtual s_physlib_solver_result *runtime();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	virtual long result_count() const { return k_physlib_prismatic_results; }
	/* Return true if the travel limits are in order and body B's directions pass the unit length
	   and perpendicularity checks. The minimum must not exceed the maximum.
	   For axis_b and perpendicular_b, the absolute dot product and each squared length's difference
	   from one must be below 0.00001. The check ignores axis_a. */
	virtual s_physlib_bool_result valid() const;
	virtual long kind() const { return _physlib_joint_kind_prismatic; }
	/* Copy the slider settings and check them. The values stay in place even if validation fails. */
	void import_fields(s_physlib_prismatic_description const *description);
	void export_description(s_physlib_prismatic_description *description) const;
	void import_description(s_physlib_prismatic_description const *description);
	virtual void info(s_physlib_constraint_info *output) const;
};

#include "physlib_contact_constraints.h"
#endif
