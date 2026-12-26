// @flags /O2 /GL-
// The physics world accepts rigid bodies, query volumes, constraints, actions and collision
// filters through one entry point. The object's type determines how it joins the world.
#include "havok_world.h"
#include "havok_type_descriptor.h"
#include "havok_world_object_dispatch.h"
#include "havok_rigid_body_descriptor.h"
#include "havok_object_base.h"
#include "havok_class_descriptors.h"

struct s_havok_type_check_result
{
	bool value;

	s_havok_type_check_result(bool value_)
	{
		value = value_;
	}
};

class c_havok_type_chain_entry
{
public:
	long field_0;
	long field_4;
	long field_8;
	c_havok_type_chain_entry *next;
};

class c_havok_typed_object;

class c_havok_type_check : public c_havok_type_chain_entry
{
public:
	s_havok_type_check_result is_in(c_havok_typed_object *owner) const;
};

// is_in starts at the object's own descriptor and follows next to each parent.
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

class c_contact_query_world
{
public:
	void *add(void *volume);
	void *add(dword address) { return add((void *)address); }
};

struct s_havok_world_constraint_view
{
	void *havok_world_add_constraint(void *constraint);
	void *havok_world_add_constraint(dword address) { return havok_world_add_constraint((void *)address); }
};

class c_havok_world_action;

class c_havok_island_entity_remover
{
public:
	c_havok_world_action *havok_world_add_action(c_havok_world_action *action);
};

class c_havok_collision_group_filter;

// The dispatcher constructs s_havok_world_option from a byte and copies it by value to match the original's code.
#define HAVOK_WORLD_OPTION_CONSTRUCTORS \
	s_havok_world_option(byte value) : is_enabled(value) {} \
	s_havok_world_option(s_havok_world_option const &other) : is_enabled(other.is_enabled) {}
#include "havok_world_option.h"
#undef HAVOK_WORLD_OPTION_CONSTRUCTORS

// The world uses the first matching type and ignores objects with no match. Installing a filter
// here also triggers a check of existing collision pairs and volume overlaps.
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
		((c_havok_island_entity_remover *)this)->havok_world_add_action((c_havok_world_action *)object);
	}
	else if (((c_havok_type_check const *)&g_havok_filter_type)->is_in(owner).value)
	{
		((c_havok_world *)this)->havok_world_set_collision_filter((c_havok_collision_group_filter *)object, s_havok_world_option(1));
	}
}
