/* Builds a rigid body from a collision shape, a pose and physical properties. The body belongs to a component,
   the record that links a game object to its bodies. */

#ifndef PHYSLIB_RIGID_BODY_FACTORY_H
#define PHYSLIB_RIGID_BODY_FACTORY_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_physlib_body_description;

/* This view of c_physlib_rigid_body exposes the block size, which the game writes before it constructs
   the body in place, to match the original's code. physlib_body_motion_entity.h has the full layout. */
#define c_physlib_rigid_body_storage_view c_physlib_rigid_body
class c_physlib_rigid_body_storage_view
{
public:
	c_physlib_rigid_body_storage_view(s_physlib_body_description const *description);

	void const *vtable;
	word allocation_size;
	byte rest_of_body[0x9a];
};
CHECK_OFFSET(c_physlib_rigid_body_storage_view, allocation_size, 0x4);
CHECK_SIZE(c_physlib_rigid_body_storage_view, 0xa0);
#undef c_physlib_rigid_body_storage_view

struct s_physlib_component;
struct s_physlib_shape_wrapper;
struct s_physlib_vector4;
struct s_physlib_rotation;
struct s_physlib_pose;

/* Builds a rigid body for the component and returns it.
   keep_tree: a MOPP shape is a search tree around the shape that it wraps. Without keep_tree the body gets the
   wrapped shape alone.
   fold_transform: a transform wrapper is a shape that holds a child and a local transform. If the shape that is
   left is such a wrapper and fold_transform is set, the body gets the child. The local transform is composed with
   the pose, and the center of mass moves into the child's frame. The component keeps the inverse of the local
   transform, and k_physlib_component_transformed_flag tells pose queries to use it.
   motion_kind: an object with fixed motion gets _physlib_motion_kind_fixed, whatever the caller asks for.
   collision_layer: bodies in the same filter group pass through each other. All bodies created with
   _physlib_collision_layer_biped_fallen share group 0x802. The group of any other body is its object's slot plus one.
   override_layer: the body gets _collision_layer_override in place of collision_layer and keeps its group.
   The world's filter turns off collisions with the biped, vehicle, crate, machine and creature layers.
   It still allows collisions with the fixed layer. */
c_physlib_rigid_body *__fastcall physlib_component_create_rigid_body(
	s_physlib_component *component, s_physlib_shape_wrapper *shape, bool fold_transform, bool keep_tree,
	const s_physlib_vector4 *mass_center, real surface_friction, real surface_restitution,
	const s_physlib_rotation *inertia, real mass, long motion_kind, const s_physlib_pose *pose, long collision_layer,
	bool override_layer, real linear_drag, real angular_drag);

#endif
