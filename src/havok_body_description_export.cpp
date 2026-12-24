// @flags /O2 /GL-
// Havok (third-party physics library): the deleting destructor of an object
// given back with tag 0x28, and an object with a motion filling its
// description.
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"

// Fills a description with entity properties, pose, velocities, mass, inertia, damping and deactivation mode.
// @retail 0x311570 deleting c_havok_rigid_body

// fills the description from the object, then from its motion: its vectors,
// its yes-or-no answer and whatever its ninth slot writes, the inverse of its
// mass (none when the mass is 0), its counters, and whether the query lets it
// (yes when there is none)
// @retail 0x3115a0
void c_havok_body_motion_view::havok_body_get_description(s_havok_body_motion_description *description) const
{
	havok_entity_get_description(description);
	description->transform_translation = motion->transform_translation;
	description->orientation = motion->orientation;
	description->linear_velocity = motion->linear_velocity;
	description->angular_velocity = motion->angular_velocity;
	description->dynamics_kind = motion->slot_6();
	motion->slot_9(description->local_inertia_matrix);
	float mass = motion->center_and_inverse_mass.m128_f32[3];
	description->inertial_mass = mass == 0.0f ? 0.0f : 1.0f / mass;
	description->local_center_of_mass = motion->center_and_inverse_mass;
	description->field_ac = friction;
	description->linear_damping = motion->linear_damping;
	description->angular_damping = motion->angular_damping;
	description->restitution = restitution;
	c_havok_deactivator_kind_query *const asker = query;
	int allowed;
	if (asker)
	{
		allowed = asker->slot_7();
	}
	else
	{
		allowed = 1;
	}
	description->deactivator_type = allowed;
}
