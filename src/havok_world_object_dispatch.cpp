// @flags /O2 /GL-
// The physics world accepts rigid bodies, query volumes, constraints, actions and collision
// filters through one entry point. The object's type determines how it joins the world.
#include "havok_world.h"
#include "havok_type_descriptor.h"
#include "havok_world_object_dispatch.h"
#include "havok_rigid_body_descriptor.h"
#include "havok_object_base.h"
#include "havok_class_descriptors.h"
#include "havok_island_membership.h"

struct s_havok_rigid_body_class;
struct s_havok_object_class_descriptor;

struct s_havok_volume_class
{
	c_havok_type_descriptor fields;
};

struct s_havok_constraint_class
{
	c_havok_type_descriptor fields;
};

struct s_havok_action_class
{
	c_havok_type_descriptor fields;
};

struct s_havok_filter_class
{
	c_havok_type_descriptor fields;
};

// The second argument identifies the parent type. The fourth gives the description size in bytes.
s_havok_volume_class g_havok_query_volume_type = {
	c_havok_type_descriptor(0, (long)&g_havok_world_object_type, 0, 0x18, 0, 0, 0, 0) };
s_havok_constraint_class g_havok_constraint_type = {
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, 0xc, 0, 0, 0, 0) };
s_havok_action_class g_havok_action_type = {
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, 4, 0, 0, 0, 0) };
s_havok_filter_class g_havok_filter_type = {
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, 1, 0, 0, 0, 0) };

class c_havok_collision_group_filter;

// This view of s_havok_world_option has the constructor from a byte and the copy constructor to match the
// original's code.
#define s_havok_world_option_byte_view s_havok_world_option
struct s_havok_world_option_byte_view
{
	byte is_enabled;

	s_havok_world_option_byte_view(byte value) : is_enabled(value) {}
	s_havok_world_option_byte_view(s_havok_world_option_byte_view const &other) : is_enabled(other.is_enabled) {}
};
#undef s_havok_world_option_byte_view

// Adds an object to the world according to its type. The first matching type wins.
// The world ignores objects with no match. Installing a filter here also triggers
// a check of existing collision pairs and volume overlaps.
// @retail 0x3109b0
void c_havok_world::add_referenced_object(dword object)
{
	c_havok_typed_object *owner = (c_havok_typed_object *)object;
	if (((c_havok_type_check const *)&g_havok_rigid_body_type)->is_in(owner).value)
	{
		((hkWorld *)this)->entity_world_insert((hkEntity *)object);
	}
	else if (((c_havok_type_check const *)&g_havok_query_volume_type)->is_in(owner).value)
	{
		((c_contact_query_world *)this)->add(object);
	}
	else if (((c_havok_type_check const *)&g_havok_constraint_type)->is_in(owner).value)
	{
		((s_havok_world_constraint_view *)this)->havok_world_add_constraint(object);
	}
	else if (((c_havok_type_check const *)&g_havok_action_type)->is_in(owner).value)
	{
		((c_havok_world_island_membership *)this)->havok_world_add_action((c_havok_world_action *)object);
	}
	else if (((c_havok_type_check const *)&g_havok_filter_type)->is_in(owner).value)
	{
		((c_havok_world *)this)->havok_world_set_collision_filter((c_havok_collision_group_filter *)object, s_havok_world_option(1));
	}
}
