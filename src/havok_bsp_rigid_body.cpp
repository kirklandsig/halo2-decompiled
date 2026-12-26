// @flags /O2 /Gr
// Builds the fixed physics body of the level.
#include "base_definitions.h"
#include "havok_components.h"
#include "havok_bsp_shape_owner.h"
#include "havok_bsp_rigid_body.h"
#include <new>
#include "game_state_module_callbacks.h"

#define k_havok_array_external_storage_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_bsp_shape_marker 0xcabcabb0

enum e_havok_memory_tag
{
	_havok_memory_tag_array = 0x12,
	_havok_memory_tag_shape = 0x22,
	_havok_memory_tag_entity = 0x28
};

enum e_havok_collision_layer
{
	_havok_collision_layer_fixed = 1
};

enum e_havok_dynamics_mode
{
	_havok_dynamics_mode_fixed = 7
};

// The allocator returns a block of size bytes. The tag identifies its use.
class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_block(long size, long tag) = 0;
};
struct s_havok_shape_wrapper;
class c_component_rotation
{
public:
	hkVector4 value;
	void set(hkRotation const &rotation);
};
struct s_havok_rotation_quaternion
{
	__m128 components;
	void havok_quaternion_normalize();
};
struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};
struct s_havok_body_description
{
	long collision_filter;
	s_havok_shape_wrapper *collision_shape;
	long field_8;
	void *properties;
	long field_10;
	dword property_capacity_and_flags;
	byte field_18[8];
	hkVector4 field_20;
	c_component_rotation field_30;
	byte field_40[0x20];
	hkRotation field_60;
	hkVector4 field_90;
	real field_a0, field_a4, field_a8, field_ac, field_b0;
	byte dynamics_mode;
	s_havok_body_description();
	~s_havok_body_description()
	{
		if (!(property_capacity_and_flags & k_havok_array_external_storage_flag))
		{
			g_havok_memory_allocator->release_block((long)properties,
				(property_capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_entity_property),
				_havok_memory_tag_array);
		}
	}
};
class c_havok_rigid_body
{
public:
	long field_0;
	word allocation_size;
	byte field_6[0x9a];
	c_havok_rigid_body(const s_havok_body_description *description);
};

struct s_havok_body_observer_list;
// This flag enables the wrapper around the level's shape. It stays set throughout the game.
volatile byte g_havok_bsp_wrap_shape_enabled = 1;

// Creates the level's fixed body with no object component (NONE). k_havok_bsp_shape_marker marks the tree
// shape and its wrapper for havok_cd_body_shape_key_get. The body keeps its own reference.
// @retail 0x1c3b70
void havok_bsp_create_fixed_body()
{
	// Some fields are set before construction to match the original's code. The collection and wrapper use them when
	// returning their blocks to the allocator.
	c_havok_level_surface_collection *collection = (c_havok_level_surface_collection *)
		((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
			sizeof(c_havok_level_surface_collection), _havok_memory_tag_shape);
	collection->size_and_flags = sizeof(c_havok_level_surface_collection);
	collection = new (collection) c_havok_level_surface_collection;
	c_havok_level_tree_shape *shape_owner = havok_bsp_create_shape_owner((c_havok_reference_counted *)collection);
	*(volatile dword *)shape_owner->user_data = k_havok_bsp_shape_marker;
	c_havok_child_shape_wrapper *wrapper = NULL;
	if (g_havok_bsp_wrap_shape_enabled)
	{
		c_havok_child_shape_wrapper *new_wrapper = (c_havok_child_shape_wrapper *)
			((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
				sizeof(c_havok_child_shape_wrapper), _havok_memory_tag_shape);
		new_wrapper->user_value = 0;
		new_wrapper->size_and_flags = sizeof(c_havok_child_shape_wrapper);
		new_wrapper->reference_count = 1;
		new_wrapper = new (new_wrapper) c_havok_child_shape_wrapper;
		new_wrapper->wrapped_shape = (c_havok_reference_counted *)shape_owner;
		++shape_owner->reference_count;
		wrapper = new_wrapper;
		new_wrapper->user_value = k_havok_bsp_shape_marker;
	}

	s_havok_body_description description;
	description.collision_shape = (s_havok_shape_wrapper *)(g_havok_bsp_wrap_shape_enabled ? (void *)wrapper : (void *)shape_owner);
	description.collision_filter = _havok_collision_layer_fixed;
	description.dynamics_mode = _havok_dynamics_mode_fixed;
	c_havok_rigid_body *body = (c_havok_rigid_body *)
		((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
			sizeof(c_havok_rigid_body), _havok_memory_tag_entity);
	body->allocation_size = sizeof(c_havok_rigid_body);
	body = new (body) c_havok_rigid_body(&description);
	g_havok_bsp_rigid_body = (s_havok_body_observer_list *)body;
	havok_entity_component_index_set((hkEntity *)body, NONE);

	// Drop the construction references. The body retains its shape, the wrapper retains its child
	// and the tree shape retains the collection.
	havok_reference_remove((c_havok_reference_counted *)shape_owner);
	havok_reference_remove((c_havok_reference_counted *)collection);
	if (g_havok_bsp_wrap_shape_enabled)
	{
		havok_reference_remove((c_havok_reference_counted *)wrapper);
	}
}
