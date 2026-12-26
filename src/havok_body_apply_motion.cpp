// @flags /O2 /GL-
// Applying the motion part of a description to a rigid body that already exists: the kind of motion, the
// velocities, mass, damping and deactivator, and the body's friction and restitution.
// Havok is a third-party physics library.
#include "havok_motion_description.h"
#include "havok_components.h"

enum
{
	_havok_motion_kind_keyframed = 6,
	_havok_motion_kind_fixed = 7
};

// These motion slots let the body apply the settings in its description.
class c_havok_motion_settings_target
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// Returns the motion kind.
	virtual int slot_6() { return 0; }
	// Sets the mass.
	virtual void slot_7(float mass) {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	// Sets the inertia matrix.
	virtual void slot_11(void const *matrix) {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual void slot_14() {}
	// Sets the centre of mass.
	virtual void slot_15(__m128 const *center) {}
	virtual void slot_16() {}
	virtual void slot_17() {}
	virtual void slot_18() {}
	virtual void slot_19() {}
	// These slots set linear and angular velocity, respectively.
	virtual void slot_20(__m128 const *velocity) {}
	virtual void slot_21(__m128 const *velocity) {}

	char unknown4[0x14 - 0x4];
	long linear_damping;
	long angular_damping;
};

class c_havok_entity_deactivator_view
{
public:
	void update(long value);
};

// A fixed or keyframed body without a saved dynamic motion can refuse a change to dynamic motion.
// Use the resulting kind to decide which settings apply. Fixed bodies take only friction and
// restitution. Keyframed bodies skip mass, inertia and centre of mass. Before setting each velocity,
// the body requests activation if its island is asleep.
// @retail 0x312150
void c_havok_body_motion_view::havok_body_apply_motion_settings(s_havok_body_motion_description const *description)
{
	havok_body_set_motion_type(description->dynamics_kind);
	c_havok_motion_settings_target *motion_state = (c_havok_motion_settings_target *)motion;
	if (motion_state->slot_6() != _havok_motion_kind_fixed)
	{
		hkRigidBody *body = (hkRigidBody *)this;
		if (!body->body_is_simulating().m_bool && group)
		{
			body->activate();
		}
		((c_havok_motion_settings_target *)motion)->slot_20(&description->linear_velocity);
		if (!body->body_is_simulating().m_bool && group)
		{
			body->activate();
		}
		((c_havok_motion_settings_target *)motion)->slot_21(&description->angular_velocity);
		if (((c_havok_motion_settings_target *)motion)->slot_6() != _havok_motion_kind_keyframed)
		{
			((c_havok_motion_settings_target *)motion)->slot_11(description->local_inertia_matrix);
			((c_havok_motion_settings_target *)motion)->slot_15(&description->local_center_of_mass);
			((c_havok_motion_settings_target *)motion)->slot_7(description->inertial_mass);
		}
		((c_havok_motion_settings_target *)motion)->linear_damping = description->linear_damping_bits;
		((c_havok_motion_settings_target *)motion)->angular_damping = description->angular_damping_bits;
		// A matching deactivator skips the update. The jump is written this way to match the original's code.
		if (query)
		{
			int const requested_deactivator_type = description->deactivator_type;
			if (query->slot_7() == requested_deactivator_type)
			{
				goto after_update;
			}
		}
		((c_havok_entity_deactivator_view *)this)->update(description->deactivator_type);
	}
after_update:
	friction = description->friction;
	restitution = description->restitution;
}
