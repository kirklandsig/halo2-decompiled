// @flags /O2 /GL-
// Havok (third-party physics library): a body set from its description: its
// motion's kind; unless the body is fixed, its velocities (the body woken
// first when it sleeps in a group), its mass properties unless it is
// keyframed, two of the motion's words and the kind of its shared object;
// and two values of its own.
#include "motion_description_3115a0.h"
#include "havok_components.h"

// the motion with the slots this function calls
class c_havok_motion_settings_target
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// the motion's kind
	virtual int slot_6() { return 0; }
	// sets the mass
	virtual void slot_7(float mass) {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	// sets the inertia matrix
	virtual void slot_11(void const *matrix) {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual void slot_14() {}
	// sets the centre of mass
	virtual void slot_15(__m128 const *center) {}
	virtual void slot_16() {}
	virtual void slot_17() {}
	virtual void slot_18() {}
	virtual void slot_19() {}
	// set the linear and the angular velocity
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

// Sets the motion type and applies the permitted velocity, mass, damping and deactivation settings.
// @retail 0x312150
void c_havok_body_motion_view::havok_body_apply_motion_settings(s_havok_body_motion_description const *description)
{
	havok_body_set_motion_type(description->dynamics_kind);
	c_havok_motion_settings_target *state = (c_havok_motion_settings_target *)motion;
	if (state->slot_6() != 7)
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
		if (((c_havok_motion_settings_target *)motion)->slot_6() != 6)
		{
			((c_havok_motion_settings_target *)motion)->slot_11(description->local_inertia_matrix);
			((c_havok_motion_settings_target *)motion)->slot_15(&description->local_center_of_mass);
			((c_havok_motion_settings_target *)motion)->slot_7(description->inertial_mass);
		}
		((c_havok_motion_settings_target *)motion)->linear_damping = description->linear_damping;
		((c_havok_motion_settings_target *)motion)->angular_damping = description->angular_damping;
		// the query is asked whether it lets the body through: when it does
		// and its answer is the one the description holds, nothing is updated,
		// so the jump leaves the update to the other cases
		if (query)
		{
			int const allowed = description->deactivator_type;
			if (query->slot_7() == allowed)
			{
				goto after_update;
			}
		}
		((c_havok_entity_deactivator_view *)this)->update(description->deactivator_type);
	}
after_update:
	friction = description->field_ac;
	restitution = description->restitution;
}
