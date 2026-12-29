// @flags /O2 /GL-
// The physics world accepts rigid bodies, query volumes, constraints, actions and collision
// filters through one entry point. The object's type determines how it joins the world.
// A constraint joins two bodies. An action is an object that works on one or more bodies. An island,
// a group of bodies simulated together, calls its actions before its bodies move whenever it integrates.
#include "physlib_world.h"
#include "physlib_world_object_descriptions.h"
#include "physlib_constraint_types.h"
#include "physlib_type_descriptor.h"
#include "physlib_world_object_dispatch.h"
#include "physlib_rigid_body_descriptor.h"
#include "physlib_object_base.h"
#include "physlib_class_descriptors.h"
#include "physlib_island_membership.h"

struct s_physlib_volume_class
{
	c_physlib_type_descriptor fields;
};

struct s_physlib_constraint_class
{
	c_physlib_type_descriptor fields;
};

struct s_physlib_action_class
{
	c_physlib_type_descriptor fields;
};

struct s_physlib_filter_class
{
	c_physlib_type_descriptor fields;
};

enum { k_physlib_action_description_bytes = 4, k_physlib_filter_description_bytes = 1 };

// The second argument identifies the parent type. The fourth gives the description size in bytes.
s_physlib_volume_class g_physlib_query_volume_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_world_object_type, 0, (long)sizeof(s_physlib_query_volume_description), 0, 0, 0, 0) };
s_physlib_constraint_class g_physlib_constraint_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_base_type_descriptor, 0, (long)sizeof(s_physlib_constraint_description), 0, 0, 0, 0) };
s_physlib_action_class g_physlib_action_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_base_type_descriptor, 0, k_physlib_action_description_bytes, 0, 0, 0,
		0) };
s_physlib_filter_class g_physlib_filter_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_base_type_descriptor, 0, k_physlib_filter_description_bytes, 0, 0, 0,
		0) };

// This view of s_physlib_world_option has the constructor from a byte and the copy constructor to match the
// original's code.
#define s_physlib_world_option_byte_view s_physlib_world_option
struct s_physlib_world_option_byte_view
{
	byte is_enabled;

	s_physlib_world_option_byte_view(byte value) : is_enabled(value) {}
	s_physlib_world_option_byte_view(s_physlib_world_option_byte_view const &other) : is_enabled(other.is_enabled) {}
};
#undef s_physlib_world_option_byte_view

// Adds an object to the world according to its type. The first matching type wins.
// The world ignores objects with no match. Installing a filter here also triggers
// a check of existing collision pairs and volume overlaps.
// @retail 0x3109b0
void c_physlib_world::add_referenced_object(dword object)
{
	// The type test needs only the descriptor lookup shared by these objects.
	c_physlib_typed_object *typed_object = (c_physlib_typed_object *)object;
	if (((c_physlib_type_check const *)&g_physlib_rigid_body_type)->is_in(typed_object).value)
	{
		((c_physlib_game_world *)this)->entity_world_insert((c_physlib_entity_view *)object);
	}
	else if (((c_physlib_type_check const *)&g_physlib_query_volume_type)->is_in(typed_object).value)
	{
		((c_contact_query_world *)this)->add(object);
	}
	else if (((c_physlib_type_check const *)&g_physlib_constraint_type)->is_in(typed_object).value)
	{
		((s_physlib_world_constraint_view *)this)->physlib_world_add_constraint(object);
	}
	else if (((c_physlib_type_check const *)&g_physlib_action_type)->is_in(typed_object).value)
	{
		((c_physlib_world_island_membership *)this)->physlib_world_add_action((c_physlib_world_action *)object);
	}
	else if (((c_physlib_type_check const *)&g_physlib_filter_type)->is_in(typed_object).value)
	{
		physlib_world_set_collision_filter((c_physlib_collision_group_filter *)object, s_physlib_world_option(1));
	}
}
