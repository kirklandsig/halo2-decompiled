/* Havok builds a rigid body from a component's collision shape, pose and physical properties. */

#ifndef HAVOK_RIGID_BODY_FACTORY_H
#define HAVOK_RIGID_BODY_FACTORY_H

#include "base_definitions.h"

class c_havok_rigid_body;
struct s_havok_component;
struct s_havok_shape_wrapper;
struct hkVector4;
struct hkRotation;
struct hkTransform;

/* Return a new body. Unless keep_tree is set, unwrap a shape tree first. If fold_transform is set and
   the resulting shape wraps a transform, compose it with the world pose and move the center of mass
   into the child's frame. Save the inverse on the component and set bit 6 so pose queries use it.
   Fixed objects force motion mode 7. Layer 10 shares filter group 0x802. Other layers use the object
   slot plus one. Overriding the layer selects layer 2 without changing the group. */
c_havok_rigid_body *__fastcall havok_component_create_rigid_body(
	s_havok_component *component, s_havok_shape_wrapper *shape, bool fold_transform, bool keep_tree,
	const hkVector4 *mass_center, real surface_friction, real surface_restitution,
	const hkRotation *inertia, real mass, long motion_kind, const hkTransform *pose, long collision_layer,
	bool override_layer, real linear_drag, real angular_drag);

#endif
