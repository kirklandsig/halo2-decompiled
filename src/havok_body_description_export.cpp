// @flags /O2 /GL-
// Exports a rigid body's settings and pose. The description must start with an empty property list
// because export appends the body's properties. havok_body_set_description works the other way:
// it applies a description to a body, but leaves the pose alone.
// This file also identifies the destructor that returns the body's storage to the allocator.
// Havok is a third-party physics library.
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"

enum
{
	_havok_deactivator_type_shared = 1
};

// The compiler generates the deleting destructor. It destroys the body, then returns its block with tag 0x28
// (k_havok_entity_allocation_tag). The destructor itself is in havok_body_description_and_destruction.cpp.
// @retail 0x311570 deleting c_havok_rigid_body

// Fills the description with the body's entity settings, pose and motion settings.
// Zero inverse mass gives zero mass. For a body without a deactivator, the description selects
// the shared deactivator, which keeps the body awake.
// @retail 0x3115a0
void c_havok_body_motion_view::havok_body_get_description(s_havok_body_motion_description *description) const
{
	havok_entity_get_description(description);
	description->transform_translation = motion->transform_translation;
	description->orientation = motion->orientation;
	description->linear_velocity = motion->linear_velocity;
	description->angular_velocity = motion->angular_velocity;
	description->dynamics_kind = motion->kind();
	motion->inertia(description->local_inertia_matrix);
	float inverse_mass = motion->center_and_inverse_mass.m128_f32[3];
	description->inertial_mass = inverse_mass == 0.0f ? 0.0f : 1.0f / inverse_mass;
	description->local_center_of_mass = motion->center_and_inverse_mass;
	description->friction = friction;
	description->linear_damping_bits = motion->linear_damping;
	description->angular_damping_bits = motion->angular_damping;
	description->restitution = restitution;
	c_havok_deactivator_kind_query *const own_deactivator = deactivator;
	int deactivator_type;
	if (own_deactivator)
	{
		deactivator_type = own_deactivator->kind();
	}
	else
	{
		deactivator_type = _havok_deactivator_type_shared;
	}
	description->deactivator_type = deactivator_type;
}
