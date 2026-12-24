// Havok uses a common description for the collision settings and properties of entities
// and query volumes. Entities add material and contact settings. Placed shapes add a transform.

#ifndef HAVOK_WORLD_OBJECT_DESCRIPTIONS_H
#define HAVOK_WORLD_OBJECT_DESCRIPTIONS_H

#include "havok_growable_array.h"
#include "havok_matrix_compare.h"
#include <string.h>

struct s_havok_description_property
{
	long key;
	long stored_setting;
};

struct s_havok_description_property_array
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_description_property)
	s_havok_description_property &operator[](int index) { return data[index]; }
	s_havok_description_property const &operator[](int index) const { return data[index]; }

	// The caller must reserve space before appending a property.
	void append_unchecked(s_havok_description_property const *value)
	{
		long index = size;
		s_havok_description_property *items = data;
		s_havok_description_property saved = *value;
		memcpy(&items[index], &saved, sizeof(saved));
		size++;
	}
};

struct s_havok_world_object_description
{
	// A new description has no shape, a zero filter, broad phase type 1 and an empty property list.
	s_havok_world_object_description();

	long collision_filter;
	void *collision_shape;
	unsigned char broadphase_type;
	s_havok_description_property_array pairs;
};

// These fields follow the layout of c_havok_world_shape_owner through its array of eight-byte properties.
class c_havok_object_property_view
{
public:
	char unknown0[0xc];
	void *collision_shape;
	char unknown10[0x24 - 0x10];
	unsigned char broadphase_type;
	long collision_filter;
	char unknown2c[0x30 - 0x2c];
	s_havok_description_property_array pairs;

	// Export appends the object's properties, so the description must start with an empty list.
	void havok_world_object_get_description(s_havok_world_object_description *description) const;

	// Applying a description replaces the filter and properties. The constructor sets the
	// shape and broad phase type separately.
	void havok_world_object_apply_properties(s_havok_world_object_description const *description);
};

// havok_body_get_description reads the body's motion and asks its deactivator for its type.
class c_havok_motion_export_view;
class c_havok_deactivator_kind_query;

struct s_havok_entity_description : s_havok_world_object_description
{
	// Material kind defaults to 1 and contact delay to -1. The contact manager reads -1 as
	// 65,535 ticks and uses the shorter of the two bodies' delays.
	s_havok_entity_description();

	unsigned char material_kind;
	short contact_delay_ticks;
};

class c_havok_entity_configuration : public c_havok_object_property_view
{
public:
	c_havok_motion_export_view *motion;
	char unknown40[0x44 - 0x40];
	// The group points to the entity's simulation island or is null outside a world.
	void *group;
	unsigned char material_kind;
	char unknown49[0x4c - 0x49];
	long friction;
	long restitution;
	c_havok_deactivator_kind_query *query;
	char unknown58[0x5c - 0x58];
	short contact_delay_ticks;

	void havok_entity_get_description(s_havok_entity_description *description) const;
	void havok_entity_apply_description(s_havok_entity_description const *description);
};

// Query volumes inherit the world object defaults unchanged.
struct s_havok_query_volume_description : s_havok_world_object_description
{
	s_havok_query_volume_description();
};

// Three rotation columns and a translation place the query shape in the world.
struct s_havok_query_transform
{
	s_havok_comparable_matrix rotation;
	__m128 translation;

	// The tolerance applies separately to the x, y and z components of each column and the translation.
	s_havok_matrix_comparison_result equal_within(s_havok_query_transform const &other, float tolerance) const;
};

// A placed shape starts with the identity transform.
struct s_havok_placed_shape_description : s_havok_query_volume_description
{
	s_havok_placed_shape_description();

	s_havok_query_transform transform;
};

#endif
