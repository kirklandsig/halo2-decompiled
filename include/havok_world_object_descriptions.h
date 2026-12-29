/* Havok uses a common description for the collision settings and properties of entities
   and query volumes. Entities add contact settings. Placed shapes add a transform.
   An object can write its settings to a description or take them from one.
   c_havok_object_property_view and c_havok_entity_configuration are the live objects with the methods for that. */

#ifndef HAVOK_WORLD_OBJECT_DESCRIPTIONS_H
#define HAVOK_WORLD_OBJECT_DESCRIPTIONS_H

#include "havok_growable_array.h"
#include "havok_matrix_compare.h"
#include "layout_checks.h"
#include <string.h>

/* One property of a world object: a key and the four-byte value stored under it. The game uses
   properties to link a body to its component.
   Descriptions and live objects copy both words together. s_havok_entity_property
   in havok_components.h wraps the value for individual lookups. */
struct s_havok_description_property
{
	long key;
	long value;
};

/* A world object and its description each keep their own list of properties. */
struct s_havok_description_property_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_description_property)
	s_havok_description_property &operator[](int index) { return data[index]; }
	s_havok_description_property const &operator[](int index) const { return data[index]; }

	/* Append a copy of the property. The caller must reserve space first. */
	void append_unchecked(s_havok_description_property const *property)
	{
		long index = size;
		s_havok_description_property *items = data;
		s_havok_description_property saved = *property;
		memcpy(&items[index], &saved, sizeof(saved));
		size++;
	}
};

/* Settings shared by entity and query volume descriptions. The object retains the shape on construction. */
struct s_havok_world_object_description
{
	/* Initialize the description with the broad phase type of an entity (_havok_collidable_kind_rigid_body, 1),
	   no shape, a zero filter and an empty property list.
	   The broad phase searches for objects whose bounding boxes overlap. */
	s_havok_world_object_description();

	long collision_filter;
	void *collision_shape;
	unsigned char broadphase_type;
	s_havok_description_property_array properties;
};

/* A live world object, an entity or a query volume. This view of c_havok_world_object (havok_world_object.h) has
   plain fields where the whole object has records for its shape, its place in the broad phase and its
   properties. Its fields follow the layout of c_havok_world_shape_owner through the property array. */
class c_havok_object_property_view
{
public:
	void const *vtable;
	unsigned short size_and_flags; /* Block size in bytes. The high bit marks a registered name. */
	unsigned short reference_count;
	long world; /* Zero until the object joins a world. */
	void *collision_shape;
	long key; /* Key in the parent collection. A standalone shape has key -1 and no parent. */
	/* Address of an s_havok_query_placement (havok_query_transform.h). A placed volume keeps its bounds there
	   in place of the centers of mass. */
	long placement;
	long parent; /* Address of the parent body, zero at the root. */
	long sweep_box_index;
	long object_id;
	unsigned char broadphase_type; /* Descriptions copy only the low byte of the type. */
	long collision_filter;
	void *owner; /* This object itself. Collision detection gets the fields from collision_shape on and finds it here. */
	s_havok_description_property_array properties;

	/* Copy the shape, broad phase type and filter. Appending the properties requires an empty list. */
	void havok_world_object_get_description(s_havok_world_object_description *description) const;

	/* Replace the filter and properties with those in the description.
	   The constructor sets the shape and broad phase type separately. */
	void havok_world_object_apply_properties(s_havok_world_object_description const *description);
};
CHECK_OFFSET(c_havok_object_property_view, collision_shape, 0xc);
CHECK_OFFSET(c_havok_object_property_view, broadphase_type, 0x24);
CHECK_OFFSET(c_havok_object_property_view, properties, 0x30);

/* havok_body_get_description reads the body's motion and asks its deactivator for its type. */
class c_havok_motion_export_view;
class c_havok_deactivator_kind_query;

/* Entity settings carried in a rigid body description. */
struct s_havok_entity_description : s_havok_world_object_description
{
	/* Set the response type to _contact_response_constraint and the contact report delay to -1.
	   Between reports the manager skips the smaller of the two unsigned delays,
	   so two default bodies report every 65,536 calls. */
	s_havok_entity_description();

	/* What happens when this body touches another. The values of the two bodies decide together.
	   _contact_response_constraint (1) keeps them apart, _contact_response_report_only (2) only reports
	   the contact and _contact_response_ignore (3) ignores it. The constants are in havok_contact_response.h. */
	unsigned char response_type;
	short contact_report_delay; /* Unsigned number of processed-contact calls to skip. */
};

/* The live entity also keeps its motion, island and deactivator. An island is a group
   of bodies that sleep and wake together. The deactivator tests whether the body can
   sleep. The shared deactivator always votes against sleep. */
class c_havok_entity_configuration : public c_havok_object_property_view
{
public:
	c_havok_motion_export_view *motion;
	unsigned char is_immovable; /* Fixed bodies share the fixed island. */
	char pad_41[3];
	void *simulation_island; /* Null outside a world. */
	unsigned char response_type; /* As in s_havok_entity_description. */
	char pad_49[3];
	/* Both hold the bits of a float. The description of a rigid body copies them. */
	long friction;
	long restitution;
	c_havok_deactivator_kind_query *deactivator; /* A null pointer exports the shared type. */
	long island_index; /* Position in the island's body list, initially NONE. */
	short contact_report_delay; /* Unsigned number of processed-contact calls to skip. */

	/* Add the response type and delay to the world object settings. Start with an empty property list. */
	void havok_entity_get_description(s_havok_entity_description *description) const;

	/* Replace the filter, properties, response type and delay. Motion and placement stay unchanged. */
	void havok_entity_apply_description(s_havok_entity_description const *description);
};
CHECK_OFFSET(c_havok_entity_configuration, motion, 0x3c);
CHECK_OFFSET(c_havok_entity_configuration, response_type, 0x48);
CHECK_OFFSET(c_havok_entity_configuration, contact_report_delay, 0x5c);

/* A query volume description inherits the broad phase type of an entity. The box and placed shape
   constructors give the volume itself the type of a query volume, k_havok_broadphase_volume_kind (2). */
struct s_havok_query_volume_description : s_havok_world_object_description
{
	s_havok_query_volume_description();
};

/* Three rotation columns and a translation place the query shape in the world. */
struct s_havok_query_transform
{
	s_havok_comparable_matrix rotation;
	__m128 translation;

	/* Return true if no x, y or z component of any column or the translation differs by more than tolerance. */
	s_havok_bool_result equal_within(s_havok_query_transform const &other, float tolerance) const;
};

/* A placed shape starts with the identity transform. */
struct s_havok_placed_shape_description : s_havok_query_volume_description
{
	s_havok_placed_shape_description();

	s_havok_query_transform transform;
};

#endif
