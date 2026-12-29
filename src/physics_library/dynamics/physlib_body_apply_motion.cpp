// @flags /O2 /GL-
// Applying the motion part of a description to a rigid body that already exists: the kind of motion, the
// velocities, mass, damping and deactivator (the policy for putting the body to sleep), and the body's
// friction and restitution.
#include "physlib_motion_kinds.h"
#include "physlib_motion_description.h"
#include "physlib_components.h"
#include "physlib_motion_deactivator.h"

// The body's motion view exposes the damping fields but lacks the velocity and inertia setters.
// This view supplies those calls and reads the motion kind as an int. Unused methods omit their
// signatures and only hold their places in the table declared by c_motion_dispatch in physlib_motion_base.h.
class c_physlib_motion_settings_target
{
public:
	virtual void destroy() {}
	virtual void integrate() {}
	virtual void apply_accumulated() {}
	virtual void write_state() {}
	virtual void read_state() {}
	virtual void output_size() {}
	// Returns the motion kind.
	virtual int kind() { return 0; }
	// Sets the mass.
	virtual void set_mass(float mass) {}
	virtual void physlib_motion_set_inverse_mass() {}
	virtual void inertia() {}
	virtual void inertia_in_world_space() {}
	// Sets the inertia matrix.
	virtual void set_inertia(void const *matrix) {}
	virtual void set_inverse_inertia() {}
	virtual void inverse_inertia_local() {}
	virtual void inverse_inertia_world() {}
	// Sets the center of mass.
	virtual void set_local_centre(__m128 const *center) {}
	virtual void store_position() {}
	virtual void set_rotation() {}
	virtual void set_position_rotation() {}
	virtual void store_transform() {}
	// These slots set linear and angular velocity, respectively.
	virtual void store_linear_velocity(__m128 const *velocity) {}
	virtual void store_angular_velocity(__m128 const *velocity) {}
};

// Applies the description's motion settings, friction and restitution to an existing body.
// The resulting motion kind governs which settings apply because a change to dynamic motion can fail.
// Fixed bodies take only friction and restitution. Keyframed bodies follow prescribed velocities.
// They skip mass, inertia and center of mass.
// @retail 0x312150
void c_physlib_body_motion_view::physlib_body_apply_motion_settings(s_physlib_body_motion_description const *description)
{
	physlib_body_set_motion_type(description->dynamics_kind);
	c_physlib_motion_settings_target *motion_state = (c_physlib_motion_settings_target *)motion;
	if (motion_state->kind() != _physlib_motion_kind_fixed)
	{
		// Each velocity change can wake the island, the group of bodies that sleep together.
		c_physlib_rigid_body_view *body = (c_physlib_rigid_body_view *)this;
		if (!body->body_is_simulating().m_bool && simulation_island)
		{
			body->activate();
		}
		((c_physlib_motion_settings_target *)motion)->store_linear_velocity(&description->linear_velocity);
		if (!body->body_is_simulating().m_bool && simulation_island)
		{
			body->activate();
		}
		((c_physlib_motion_settings_target *)motion)->store_angular_velocity(&description->angular_velocity);
		if (((c_physlib_motion_settings_target *)motion)->kind() != _physlib_motion_kind_keyframed)
		{
			((c_physlib_motion_settings_target *)motion)->set_inertia(description->local_inertia_matrix);
			((c_physlib_motion_settings_target *)motion)->set_local_centre(&description->local_center_of_mass);
			((c_physlib_motion_settings_target *)motion)->set_mass(description->inertial_mass);
		}
		motion->linear_damping = description->linear_damping_bits;
		motion->angular_damping = description->angular_damping_bits;
		// A matching deactivator skips the update. The jump is written this way to match the original's code.
		if (deactivator)
		{
			int const requested_deactivator_type = description->deactivator_type;
			if (deactivator->kind() == requested_deactivator_type)
			{
				goto after_update;
			}
		}
		((c_physlib_entity_deactivator_view *)this)->select_deactivator(description->deactivator_type);
	}
after_update:
	friction = description->friction;
	restitution = description->restitution;
}
