// @flags /O2 /Gr
// Builds the fixed physics body of the level.
#include "havok_motion_kinds.h"
#include "base_definitions.h"
#include "havok_components.h"
#include "physics_allocator.h"
#include "havok_bsp_shape_owner.h"
#include "havok_bsp_rigid_body.h"
#include "havok_entity_registry.h"
#include "havok_rigid_body_factory.h"
#include <new>
#include "game_state_module_callbacks.h"
#include "havok_query_transform.h"
#include "havok_quaternions.h"

enum e_havok_collision_layer
{
	_havok_collision_layer_fixed = 1
};

struct s_havok_shape_wrapper;
// This view of s_havok_body_description in havok_motion_description.h has game vectors and float
// coefficients and frees its own property list to match the original's code. It measures each property with sizeof.
#define s_havok_level_body_description_view s_havok_body_description
struct s_havok_level_body_description_view
{
	long collision_filter;
	s_havok_shape_wrapper *collision_shape;
	long broadphase_type;
	void *properties;
	long property_count;
	dword property_capacity_and_flags;
	byte response_type;
	byte pad_19;
	short contact_report_delay;
	byte pad_1c[4];
	hkVector4 transform_translation;
	c_component_rotation orientation;
	hkVector4 linear_velocity;
	hkVector4 angular_velocity;
	hkRotation local_inertia_matrix;
	hkVector4 local_center_of_mass;
	real inertial_mass, linear_damping, angular_damping, friction, restitution;
	byte dynamics_kind;
	s_havok_level_body_description_view();
	~s_havok_level_body_description_view()
	{
		if (!(property_capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)properties,
				(property_capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_entity_property),
				k_havok_array_block_tag);
		}
	}
};
CHECK_OFFSET(s_havok_level_body_description_view, response_type, 0x18);
CHECK_OFFSET(s_havok_level_body_description_view, contact_report_delay, 0x1a);
CHECK_OFFSET(s_havok_level_body_description_view, transform_translation, 0x20);
#undef s_havok_level_body_description_view

struct s_havok_body_observer_list;
// This flag enables the wrapper around the level's shape. It stays set throughout the game.
volatile byte g_havok_bsp_wrap_shape_enabled = 1;

// Creates the level's fixed body with no object component (NONE). k_havok_bsp_shape_marker marks the tree
// shape and its wrapper for havok_collision_body_shape_key_get. The body retains its collision shape.
// @retail 0x1c3b70
void havok_bsp_create_fixed_body()
{
	// Some fields are set before construction to match the original's code.
	c_havok_level_surface_collection *collection = (c_havok_level_surface_collection *)
		((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
			sizeof(c_havok_level_surface_collection), k_havok_shape_memory_tag);
	collection->size_and_flags = sizeof(c_havok_level_surface_collection);
	collection = new (collection) c_havok_level_surface_collection;
	c_havok_level_tree_shape *tree_shape = havok_bsp_create_level_tree_shape((c_havok_reference_counted *)collection);
	// The marker is written as a volatile 32-bit unsigned value to match the original's code.
	*(volatile dword *)&tree_shape->user_value = k_havok_bsp_shape_marker;
	c_havok_child_shape_wrapper *wrapper = NULL;
	if (g_havok_bsp_wrap_shape_enabled)
	{
		c_havok_child_shape_wrapper *new_wrapper = (c_havok_child_shape_wrapper *)
			((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
				sizeof(c_havok_child_shape_wrapper), k_havok_shape_memory_tag);
		new_wrapper->user_value = 0;
		new_wrapper->size_and_flags = sizeof(c_havok_child_shape_wrapper);
		new_wrapper->reference_count = 1;
		new_wrapper = new (new_wrapper) c_havok_child_shape_wrapper;
		new_wrapper->wrapped_shape = (c_havok_reference_counted *)tree_shape;
		++tree_shape->reference_count;
		wrapper = new_wrapper;
		new_wrapper->user_value = k_havok_bsp_shape_marker;
	}

	s_havok_body_description description;
	description.collision_shape = (s_havok_shape_wrapper *)(g_havok_bsp_wrap_shape_enabled ? (void *)wrapper : (void *)tree_shape);
	description.collision_filter = _havok_collision_layer_fixed;
	description.dynamics_kind = _havok_motion_kind_fixed;
	c_havok_rigid_body *body = (c_havok_rigid_body *)
		((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
			sizeof(c_havok_rigid_body), k_havok_entity_allocation_tag);
	body->allocation_size = sizeof(c_havok_rigid_body);
	body = new (body) c_havok_rigid_body(&description);
	g_havok_bsp_rigid_body = (s_havok_body_observer_list *)body;
	havok_entity_component_index_set((hkEntity *)body, NONE);

	// Drop the construction references. The body retains its shape, the wrapper retains its child
	// and the tree shape retains the collection.
	havok_reference_remove((c_havok_reference_counted *)tree_shape);
	havok_reference_remove((c_havok_reference_counted *)collection);
	if (g_havok_bsp_wrap_shape_enabled)
	{
		havok_reference_remove((c_havok_reference_counted *)wrapper);
	}
}
