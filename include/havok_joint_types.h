#ifndef HAVOK_JOINT_TYPES_H
#define HAVOK_JOINT_TYPES_H
#include "havok_constraint_dependencies.h"
#include "havok_named_reference.h"

void __cdecl havok_deactivator_free(void *block);

// Description layouts follow the retail constructors and import/export copies.
// The base occupies twelve bytes, followed by aligned vector fields.
struct c_component_joint_snapshot_3 : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b;
	float length;
	c_component_joint_snapshot_3();
};
struct c_component_joint_snapshot_4 : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b;
	c_component_joint_snapshot_4();
};
struct c_component_joint_snapshot_5 : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b, axis_a, axis_b, perpendicular_b;
	__m128 frame_b[3];
	float minimum, maximum, friction;
	c_component_joint_snapshot_5();
};

// The constraints those descriptions build. Retail's vtables (ball and socket
// 0x41498c, spring 0x414b4c, prismatic 0x414ca4) give each one's result count
// and kind; the ball and socket's validity slot is the shared havok_pair_agent_is_symmetric, which
// always passes.
class c_havok_ball_socket : public havok_rigid_constraint
{
public:
	c_havok_ball_socket(c_component_joint_snapshot_4 const *description);
	virtual void *v3();
	__m128 pivot_a, pivot_b;
	s_havok_solver_result results[3];
	virtual s_havok_solver_result *runtime();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual long result_count() const { return 3; }
	virtual s_havok_matrix_comparison_result valid() const { return true; }
	virtual long kind() const { return 0; }
	void export_description(c_component_joint_snapshot_4 *description) const;
	void import_description(c_component_joint_snapshot_4 const *description);
	virtual void info(s_havok_constraint_info *output) const;
};
class c_havok_spring : public havok_rigid_constraint
{
public:
	c_havok_spring(c_component_joint_snapshot_3 const *description);
	virtual void *v3();
	__m128 pivot_a, pivot_b;
	float length;
	s_havok_solver_result results[1];
	virtual s_havok_solver_result *runtime();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual long result_count() const { return 1; }
	virtual s_havok_matrix_comparison_result valid() const;
	virtual long kind() const { return 8; }
	void export_description(c_component_joint_snapshot_3 *description) const;
	void import_description(c_component_joint_snapshot_3 const *description);
	virtual void info(s_havok_constraint_info *output) const;
};
class c_havok_prismatic : public havok_rigid_constraint
{
public:
	c_havok_prismatic(c_component_joint_snapshot_5 const *description);
	virtual void *v3();
	__m128 pivot_a, pivot_b, axis_a, axis_b, perpendicular_b;
	__m128 frame_b[3];
	float minimum, maximum, friction;
	s_havok_solver_result results[7];
	virtual s_havok_solver_result *runtime();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual long result_count() const { return 7; }
	virtual s_havok_matrix_comparison_result valid() const;
	virtual long kind() const { return 6; }
	void import_fields(c_component_joint_snapshot_5 const *description);
	void export_description(c_component_joint_snapshot_5 *description) const;
	void import_description(c_component_joint_snapshot_5 const *description);
	virtual void info(s_havok_constraint_info *output) const;
};

struct s_havok_deactivation_settings : s_havok_constraint_aggregate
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
// The counted reference owns the shared out-of-line registry teardown.
// These slots reuse the existing registry operations on the common prefix.
typedef c_havok_named_reference c_havok_deactivator_base;
// Its vector fields make it 16-byte aligned, which is why the game's havok_component_add_to_world
// allocates 0x70 bytes for the eight-byte subclass c_havok_object_deactivator.
// Retail table 0x414abc has the five registry slots, two motion tests, and kind.
class c_havok_motion_deactivator : public c_havok_deactivator_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x26, void, havok_deactivator_free)
	float radius_squared;
	byte unknown0c[4];
	__m128 position_a, rotation_a, position_b, rotation_b;
	float distance_a, angle_a, distance_b, angle_b;
	c_havok_motion_deactivator(hkEntity *entity);
	c_havok_motion_deactivator(s_havok_deactivation_settings const *description);
	virtual void *v3();
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	virtual long kind() { return 2; }
	float update_radius_squared(c_havok_deactivation_shape const *shape);
	void export_description(s_havok_deactivation_settings *description) const;
	void import_description(s_havok_deactivation_settings const *description);
};
#include "havok_contact_constraints.h"
#endif
