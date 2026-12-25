// Component snapshots describe springs, ball and socket joints and sliders.
#ifndef HAVOK_JOINT_TYPES_H
#define HAVOK_JOINT_TYPES_H
#include "havok_constraint_dependencies.h"

// The aligned pivot vectors follow a twelve-byte description base.
struct s_havok_spring_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b;
	float length;
	s_havok_spring_description();
};
struct s_havok_ball_socket_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b;
	s_havok_ball_socket_description();
};
struct s_havok_prismatic_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b, axis_a, axis_b, perpendicular_b;
	__m128 relative_rotation[3];
	float minimum, maximum, friction;
	s_havok_prismatic_description();
};

// Each joint reserves one result per solver row. The ball and socket joint always passes its
// validity check, regardless of the pivot positions.
class c_havok_ball_socket : public c_havok_rigid_constraint
{
public:
	c_havok_ball_socket(s_havok_ball_socket_description const *description);
	virtual void *get_type_descriptor();
	__m128 pivot_a, pivot_b;
	s_havok_solver_result results[3];
	virtual s_havok_solver_result *runtime();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual long result_count() const { return 3; }
	virtual s_havok_bool_result valid() const { return true; }
	virtual long kind() const { return 0; }
	void export_description(s_havok_ball_socket_description *description) const;
	void import_description(s_havok_ball_socket_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};
class c_havok_spring : public c_havok_rigid_constraint
{
public:
	c_havok_spring(s_havok_spring_description const *description);
	virtual void *get_type_descriptor();
	__m128 pivot_a, pivot_b;
	float length;
	s_havok_solver_result results[1];
	virtual s_havok_solver_result *runtime();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual long result_count() const { return 1; }
	virtual s_havok_bool_result valid() const;
	virtual long kind() const { return 8; }
	void export_description(s_havok_spring_description *description) const;
	void import_description(s_havok_spring_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};
class c_havok_prismatic : public c_havok_rigid_constraint
{
public:
	c_havok_prismatic(s_havok_prismatic_description const *description);
	virtual void *get_type_descriptor();
	__m128 pivot_a, pivot_b, axis_a, axis_b, perpendicular_b;
	__m128 relative_rotation[3];
	float minimum, maximum, friction;
	s_havok_solver_result results[7];
	virtual s_havok_solver_result *runtime();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual long result_count() const { return 7; }
	virtual s_havok_bool_result valid() const;
	virtual long kind() const { return 6; }
	void import_fields(s_havok_prismatic_description const *description);
	void export_description(s_havok_prismatic_description *description) const;
	void import_description(s_havok_prismatic_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};

#include "havok_contact_constraints.h"
#endif
