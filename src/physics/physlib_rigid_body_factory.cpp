// @flags /O2 /arch:SSE /Gr
// Builds a rigid body from a collision shape, a pose and physical properties. The body belongs to a component,
// the record that links a game object to its bodies.
#include "base_definitions.h"
#include "object_datum.h"
#include "object_attachments.h"
#include "physlib_component_body_creation.h"
#include "physlib_components.h"
#include "physics_allocator.h"
#include "physlib_shape_extents.h"
#include <new>
#include "physlib_rigid_body_factory.h"
#include "physlib_query_transform.h"
#include "physlib_quaternions.h"
#include "physlib_entity_registry.h"

// Ordinary object slots give filter groups 1 through 0x800.
// Fallen bodies share group 0x802, outside that range.
#define k_fallen_body_filter_group 0x802

// The first virtual functions of every shape, in their order. Only physlib_shape_get_kind is called here.
class c_physlib_shape_type
{
public:
	virtual void destroy() = 0;
	virtual void physlib_shape_copy_name() = 0;
	virtual void physlib_shape_set_name() = 0;
	virtual void physlib_shape_get_type_descriptor() = 0;
	virtual void add_referenced_object() = 0;
	virtual long physlib_shape_get_kind() = 0;
};

// A shape that wraps another one. Only a transform wrapper (_physlib_shape_type_transform) has local_transform, which
// places the wrapped shape.
struct s_physlib_shape_wrapper : c_physlib_shape_type
{
	word size_and_flags;
	word reference_count;
	long user_value;
	s_physlib_shape_wrapper *wrapped_shape;
	s_physlib_pose local_transform;
};

// This view of s_physlib_body_description in physlib_motion_description.h has game vectors and float
// coefficients and frees its own property list to match the original's code. It frees eight bytes for each slot,
// unless the high bit of the capacity marks storage that the list does not own.
#define s_physlib_component_body_description_view s_physlib_body_description
struct s_physlib_component_body_description_view
{
	long collision_filter;
	s_physlib_shape_wrapper *collision_shape;
	long broadphase_type;
	void *properties;
	long property_count;
	dword property_capacity_and_flags;
	byte response_type;
	byte contact_delay_padding;
	short contact_report_delay;
	byte vector_alignment_padding[4]; // The vectors start on a 16-byte boundary.
	s_physlib_vector4 transform_translation;
	c_component_rotation orientation;
	s_physlib_vector4 linear_velocity;
	s_physlib_vector4 angular_velocity;
	s_physlib_rotation local_inertia_matrix;
	s_physlib_vector4 local_center_of_mass;
	real inertial_mass, linear_damping, angular_damping, friction, restitution;
	byte dynamics_kind;
	s_physlib_component_body_description_view();
	~s_physlib_component_body_description_view()
	{
		if (!(property_capacity_and_flags & k_physlib_array_unowned_flag))
			g_physlib_memory_allocator->release_block((long)properties,
				(property_capacity_and_flags & k_physlib_array_capacity_mask) * (long)sizeof(s_physlib_entity_property),
				k_physlib_array_block_tag);
	}
};
#undef s_physlib_component_body_description_view

// Builds a rigid body for the component from a shape, a pose in the world and the physical properties, and returns it.
// An object with fixed motion overrides the requested motion.
// Bodies in the same filter group never collide. A body's group is its object's slot plus one, so the bodies of one
// object pass through each other. The bodies of fallen characters, in layer 10 (_physlib_collision_layer_biped_fallen),
// all share one group, and they keep it when override_layer moves them to _collision_layer_override.
// @retail 0x1d70d0
c_physlib_rigid_body *physlib_component_create_rigid_body(
	s_physlib_component *component, s_physlib_shape_wrapper *shape, bool fold_transform, bool keep_tree,
	const s_physlib_vector4 *mass_center, real surface_friction, real surface_restitution,
	const s_physlib_rotation *inertia, real mass, long motion_kind, const s_physlib_pose *pose,
	long collision_layer, bool override_layer, real linear_drag, real angular_drag)
{
	// The indirect accesses match the original's code.
	const s_physlib_rotation *const *inertia_source = &inertia;
	volatile long *motion_override = &motion_kind;
	long filter_group = (component->object_index & k_object_pool_index_mask) + 1;
	s_physlib_body_description description;
	c_component_rotation orientation;
	orientation.set(pose->m_rotation);
	// The attachment view exposes the object flag that fixes the body in place.
	s_object_attachment_view *object = (s_object_attachment_view *)OBJECT_DATUM_AT(component->object_index);
	if (TEST_FIELD_BIT(object->has_fixed_motion)) *motion_override = _physlib_motion_kind_fixed;
	if (collision_layer == _physlib_collision_layer_biped_fallen) filter_group = k_fallen_body_filter_group;

	// The normalization routine takes the same four components as a quaternion of the physics library.
	((s_physlib_rotation_quaternion *)&orientation)->physlib_quaternion_normalize();
	description.local_center_of_mass = *mass_center;
	description.friction = surface_friction;
	description.restitution = surface_restitution;
	description.local_inertia_matrix = **inertia_source;
	description.inertial_mass = mass;
	description.transform_translation = pose->m_translation;
	description.collision_shape = shape;
	description.dynamics_kind = (byte)*motion_override;
	description.orientation = orientation;
	// The high 16 bits select the filter group. The low five bits select the collision layer.
	description.collision_filter = (filter_group << k_collision_filter_group_shift) | (override_layer ? _collision_layer_override : collision_layer);
	description.linear_damping = linear_drag;
	description.angular_damping = angular_drag;

	// A MOPP shape is a search tree around the shape that it wraps. Without keep_tree the body gets the wrapped shape
	// alone. The model builder keeps the tree when it requests fixed or keyframed motion.
	if (!keep_tree && description.collision_shape->physlib_shape_get_kind() == _physlib_shape_type_mopp)
		description.collision_shape = description.collision_shape->wrapped_shape;

	// For a model with one body, fold the transform wrapper into the body's world pose.
	// The flag tells the component to apply the saved inverse when reading the pose back.
	// The same inverse takes the center of mass into the child's frame.
	if (fold_transform && description.collision_shape->physlib_shape_get_kind() == _physlib_shape_type_transform)
	{
		s_physlib_shape_wrapper *wrapper = description.collision_shape;
		description.collision_shape = wrapper->wrapped_shape;
		s_extent_transform child_pose;
		// Composition treats each transform as three rotation columns followed by its translation.
		child_pose.compose((const s_extent_transform *)pose, (const s_extent_transform *)&wrapper->local_transform);
		description.transform_translation.m_quad = ((s_physlib_pose const *)&child_pose)->m_translation.m_quad;
		description.orientation.set(((s_physlib_pose const *)&child_pose)->m_rotation);
		((s_physlib_rotation_quaternion *)&description.orientation)->physlib_quaternion_normalize();
		component->flags |= k_physlib_component_transformed_flag;
		component->transform.transform_set_to_inverse(wrapper->local_transform);
		c_transformed_point child_center;
		child_center.transform(&component->transform, &description.local_center_of_mass.m_quad);
		description.local_center_of_mass.m_quad = child_center.value;
	}

	// The allocator view exposes block allocation. The body records its size before construction.
	c_physlib_rigid_body *storage = (c_physlib_rigid_body *)
		((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block((long)sizeof(c_physlib_rigid_body), k_physlib_entity_allocation_tag);
	storage->allocation_size = (word)sizeof(c_physlib_rigid_body);
	return new (storage) c_physlib_rigid_body(&description);
}
