// @flags /O2 /Gr
// Builds the fixed physics body of the level.
#include "physlib_motion_kinds.h"
#include "base_definitions.h"
#include "physlib_components.h"
#include "physics_allocator.h"
#include "physlib_bsp_shape_owner.h"
#include "physlib_bsp_rigid_body.h"
#include "physlib_entity_registry.h"
#include "physlib_rigid_body_factory.h"
#include <new>
#include "game_state_module_callbacks.h"
#include "physlib_query_transform.h"
#include "physlib_quaternions.h"

enum e_physlib_collision_layer
{
	_physlib_collision_layer_fixed = 1
};

struct s_physlib_shape_wrapper;
// This view of s_physlib_body_description in physlib_motion_description.h has game vectors and float
// coefficients and frees its own property list to match the original's code. It measures each property with sizeof.
#define s_physlib_level_body_description_view s_physlib_body_description
struct s_physlib_level_body_description_view
{
	long collision_filter;
	s_physlib_shape_wrapper *collision_shape;
	long broadphase_type;
	void *properties;
	long property_count;
	dword property_capacity_and_flags;
	byte response_type;
	byte pad_19;
	short contact_report_delay;
	byte pad_1c[4];
	s_physlib_vector4 transform_translation;
	c_component_rotation orientation;
	s_physlib_vector4 linear_velocity;
	s_physlib_vector4 angular_velocity;
	s_physlib_rotation local_inertia_matrix;
	s_physlib_vector4 local_center_of_mass;
	real inertial_mass, linear_damping, angular_damping, friction, restitution;
	byte dynamics_kind;
	s_physlib_level_body_description_view();
	~s_physlib_level_body_description_view()
	{
		if (!(property_capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)properties,
				(property_capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_entity_property),
				k_physlib_array_block_tag);
		}
	}
};
CHECK_OFFSET(s_physlib_level_body_description_view, response_type, 0x18);
CHECK_OFFSET(s_physlib_level_body_description_view, contact_report_delay, 0x1a);
CHECK_OFFSET(s_physlib_level_body_description_view, transform_translation, 0x20);
#undef s_physlib_level_body_description_view

struct s_physlib_body_observer_list;
// This flag enables the wrapper around the level's shape. It stays set throughout the game.
volatile byte g_physlib_bsp_wrap_shape_enabled = 1;

// Creates the level's fixed body with no object component (NONE). k_physlib_bsp_shape_marker marks the tree
// shape and its wrapper for physlib_collision_body_shape_key_get. The body retains its collision shape.
// @retail 0x1c3b70
void physlib_bsp_create_fixed_body()
{
	// Some fields are set before construction to match the original's code.
	c_physlib_level_surface_collection *collection = (c_physlib_level_surface_collection *)
		((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
			sizeof(c_physlib_level_surface_collection), k_physlib_shape_memory_tag);
	collection->size_and_flags = sizeof(c_physlib_level_surface_collection);
	collection = new (collection) c_physlib_level_surface_collection;
	c_physlib_level_tree_shape *tree_shape =
		physlib_bsp_create_level_tree_shape((c_physlib_reference_counted *)collection);
	// The marker is written as a volatile 32-bit unsigned value to match the original's code.
	*(volatile dword *)&tree_shape->user_value = k_physlib_bsp_shape_marker;
	c_physlib_child_shape_wrapper *wrapper = NULL;
	if (g_physlib_bsp_wrap_shape_enabled)
	{
		c_physlib_child_shape_wrapper *new_wrapper = (c_physlib_child_shape_wrapper *)
			((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
				sizeof(c_physlib_child_shape_wrapper), k_physlib_shape_memory_tag);
		new_wrapper->user_value = 0;
		new_wrapper->size_and_flags = sizeof(c_physlib_child_shape_wrapper);
		new_wrapper->reference_count = 1;
		new_wrapper = new (new_wrapper) c_physlib_child_shape_wrapper;
		new_wrapper->wrapped_shape = (c_physlib_reference_counted *)tree_shape;
		++tree_shape->reference_count;
		wrapper = new_wrapper;
		new_wrapper->user_value = k_physlib_bsp_shape_marker;
	}

	s_physlib_body_description description;
	description.collision_shape = (s_physlib_shape_wrapper *)(g_physlib_bsp_wrap_shape_enabled ? (void *)wrapper : (void *)tree_shape);
	description.collision_filter = _physlib_collision_layer_fixed;
	description.dynamics_kind = _physlib_motion_kind_fixed;
	c_physlib_rigid_body *body = (c_physlib_rigid_body *)
		((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
			sizeof(c_physlib_rigid_body), k_physlib_entity_allocation_tag);
	body->allocation_size = sizeof(c_physlib_rigid_body);
	body = new (body) c_physlib_rigid_body(&description);
	g_physlib_bsp_rigid_body = (s_physlib_body_observer_list *)body;
	physlib_entity_component_index_set((c_physlib_entity_view *)body, NONE);

	// Drop the construction references. The body retains its shape, the wrapper retains its child
	// and the tree shape retains the collection.
	physlib_reference_remove((c_physlib_reference_counted *)tree_shape);
	physlib_reference_remove((c_physlib_reference_counted *)collection);
	if (g_physlib_bsp_wrap_shape_enabled)
	{
		physlib_reference_remove((c_physlib_reference_counted *)wrapper);
	}
}
