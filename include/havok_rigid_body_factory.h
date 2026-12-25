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

/* Fixed objects force motion mode 7. Layer 10 shares filter group 0x802 even if the layer changes to 2.
   Other bodies use the object slot plus one as their filter group. */
c_havok_rigid_body *__fastcall havok_component_create_rigid_body(
	s_havok_component *component, s_havok_shape_wrapper *shape, bool fold_transform, bool keep_tree,
	const hkVector4 *mass_center, real surface_friction, real surface_restitution,
	const hkRotation *inertia, real mass, long motion_kind, const hkTransform *pose, long collision_layer,
	bool override_layer, real linear_drag, real angular_drag);

#endif
