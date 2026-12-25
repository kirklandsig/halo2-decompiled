// Component snapshots describe springs, ball and socket joints and sliders.
// Each sleep test measures motion from its own reference pose and updates that pose only on failure.

#ifndef HAVOK_JOINT_TYPES_H
#define HAVOK_JOINT_TYPES_H
#include "havok_constraint_dependencies.h"
#include "havok_named_reference.h"

void __cdecl havok_deactivator_free(void *block);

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

struct s_havok_deactivation_settings : s_havok_shared_deactivator_description
{
	long radius_squared;
	real strict_distance_limit, strict_angle_limit, relaxed_distance_limit, relaxed_angle_limit;
	s_havok_deactivation_settings();
};

struct s_havok_sleep_test_result
{
	char can_sleep;
	s_havok_sleep_test_result() {}
	s_havok_sleep_test_result(bool value) : can_sleep(value) {}
};
class hkEntity;
class c_havok_deactivation_shape;

// The counted base handles name lookup and cleanup in the shared registry.
typedef c_havok_named_reference c_havok_deactivator_base;

// The two sleep tests and the kind follow the five virtual functions of the reference object.
// The vectors require 16-byte alignment. With eight more bytes in c_havok_object_deactivator,
// havok_component_add_to_world allocates 0x70 bytes for the complete object.
class c_havok_motion_deactivator : public c_havok_deactivator_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x26, void, havok_deactivator_free)
	float radius_squared;
	byte unknown0c[4];
	__m128 strict_position, strict_rotation, relaxed_position, relaxed_rotation;
	float strict_distance_limit, strict_angle_limit, relaxed_distance_limit, relaxed_angle_limit;
	c_havok_motion_deactivator(hkEntity *entity);
	c_havok_motion_deactivator(s_havok_deactivation_settings const *description);
	virtual void *get_type_descriptor();
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	virtual long kind() { return 2; }
	float update_radius_squared(c_havok_deactivation_shape const *shape);
	void export_description(s_havok_deactivation_settings *description) const;
	void import_description(s_havok_deactivation_settings const *description);
};
#include "havok_contact_constraints.h"
#endif
