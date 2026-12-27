/* Havok builds a rigid body from a component's collision shape, pose and physical properties. */

#ifndef HAVOK_RIGID_BODY_FACTORY_H
#define HAVOK_RIGID_BODY_FACTORY_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_havok_body_description;

/* This view of c_havok_rigid_body exposes the block size, which the game writes before it constructs
   the body in place, to match the original's code. havok_body_motion_entity.h has the full layout. */
#define c_havok_rigid_body_storage_view c_havok_rigid_body
class c_havok_rigid_body_storage_view
{
public:
	c_havok_rigid_body_storage_view(s_havok_body_description const *description);

	void const *vtable;
	word allocation_size;
	byte rest_of_body[0x9a];
};
CHECK_OFFSET(c_havok_rigid_body_storage_view, allocation_size, 0x4);
CHECK_SIZE(c_havok_rigid_body_storage_view, 0xa0);
#undef c_havok_rigid_body_storage_view

struct s_havok_component;
struct s_havok_shape_wrapper;
struct hkVector4;
struct hkRotation;
struct hkTransform;

/* Return a new rigid body for the component. Unless keep_tree is set, replace a MOPP search tree
   with the shape it wraps. If fold_transform is set and the resulting shape wraps a transform,
   compose it with the world pose and move the center of mass into the child's frame.
   Save the inverse on the component and set bit 6 so pose queries use it.
   Fixed objects force motion mode 7. Bodies in the same filter group pass through each other.
   Fallen characters on layer 10 share group 0x802. Other layers use the object slot plus one.
   Overriding the layer selects layer 2 without changing the group. */
c_havok_rigid_body *__fastcall havok_component_create_rigid_body(
	s_havok_component *component, s_havok_shape_wrapper *shape, bool fold_transform, bool keep_tree,
	const hkVector4 *mass_center, real surface_friction, real surface_restitution,
	const hkRotation *inertia, real mass, long motion_kind, const hkTransform *pose, long collision_layer,
	bool override_layer, real linear_drag, real angular_drag);

#endif
