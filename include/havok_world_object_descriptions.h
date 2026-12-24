#ifndef HAVOK_WORLD_OBJECT_DESCRIPTIONS_H
#define HAVOK_WORLD_OBJECT_DESCRIPTIONS_H
// Havok (third-party physics library): an object holding a reference and an
// array of 8-byte elements (the layout of 0x30b3a0's object) copies its
// settings into a description and back (havok_world_object_get_description, havok_world_object_apply_properties); its derived
// objects add their own fields after the base ones.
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
	// stores a copy of `value` after the last element, with room already made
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
	// no owner, an empty array that owns nothing, field_8 set (0x315b50)
	s_havok_world_object_description();

	long collision_filter;
	void *collision_shape;
	unsigned char broadphase_type;
	s_havok_description_property_array pairs;
};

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

	// fills the description from the object
	void havok_world_object_get_description(s_havok_world_object_description *description) const;
	// sets the object from the description
	void havok_world_object_apply_properties(s_havok_world_object_description const *description);
};

// the object's motion (havok_body_get_description reads it) and something it asks a yes-or-no
// question of
class c_havok_motion_export_view;
class c_havok_deactivator_kind_query;

// an object that adds a byte and a word to the description
struct s_havok_entity_description : s_havok_world_object_description
{
	// the byte set and the word -1 (0x315be0)
	s_havok_entity_description();

	unsigned char material_kind;
	short contact_delay_ticks;
};

class c_havok_entity_configuration : public c_havok_object_property_view
{
public:
	c_havok_motion_export_view *motion;
	char unknown40[0x44 - 0x40];
	// the group the object is simulated in, if any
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

// a description that adds nothing it sets when built (0x315b80)
struct s_havok_query_volume_description : s_havok_world_object_description
{
	s_havok_query_volume_description();
};

// a transform: three rotation columns and a translation
struct s_havok_query_transform
{
	s_havok_comparable_matrix rotation;
	__m128 translation;

	// whether the two are the same within a tolerance (0x312630)
	s_havok_matrix_comparison_result equal_within(s_havok_query_transform const &other, float tolerance) const;
};

// one that adds a transform, built as the identity (0x315ba0)
struct s_havok_placed_shape_description : s_havok_query_volume_description
{
	s_havok_placed_shape_description();

	s_havok_query_transform transform;
};

#endif
