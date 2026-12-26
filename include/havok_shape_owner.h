/* A world object stores broad-phase information and key-value properties.
   If it has a collision shape, it holds a reference to that shape. */

#ifndef HAVOK_SHAPE_OWNER_H
#define HAVOK_SHAPE_OWNER_H

#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"
#include "havok_world_object_descriptions.h"
#include "havok_collidable_body.h"

enum { k_havok_broadphase_volume_kind = 2 };

/* Each property on a world object pairs a key with the setting copied from its description. */
struct s_havok_world_object_property
{
	long key;
	long stored_setting;
};

/* The object counts properties in elements. The high capacity bit marks storage owned elsewhere. */
class c_havok_object_property_array
{
public:
	s_havok_world_object_property *data;
	long size;
	union
	{
		long capacity_and_flags;
		unsigned long capacity;
	};

	c_havok_object_property_array() : data(0), size(0), capacity(k_havok_array_unowned_flag) {}

	/* Return owned storage without clearing the array fields. */
	void release();
};

/* A collidable releases its property storage on destruction. */
struct s_havok_owned_property_array : public c_havok_object_property_array
{
	~s_havok_owned_property_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			s_havok_world_object_property *block = data;
			g_havok_block_allocator->release_block(block,
				(capacity_and_flags & k_havok_array_capacity_mask) *
					sizeof(s_havok_world_object_property),
				k_havok_array_block_tag);
		}
	}
};

/* The first three words match s_havok_broadphase_record. This view also includes the filter
   that follows the handle and initializes the type directly.
   Contact callbacks read these fields on the root through s_contact_body_view in contact_shape.h. */
struct s_havok_broadphase_filter_info
{
	long sweep_box_index;
	long object_id;
	long type;
	long collision_filter; /* Collision key. The low five bits select a layer. Equal nonzero upper halves exclude a pair. */

	__forceinline s_havok_broadphase_filter_info() : sweep_box_index(0), object_id(0),
		type(k_havok_broadphase_volume_kind), collision_filter(0) {}
	explicit s_havok_broadphase_filter_info(long broadphase_type) : sweep_box_index(0), type(broadphase_type)
	{
		object_id = 0;
		collision_filter = 0;
	}
};

/* The owner pointer leads from the collision body back to the world object. */
struct s_havok_world_collidable
{
	s_havok_collidable_body body;
	s_havok_broadphase_filter_info info;
	void *owner;
	s_havok_owned_property_array elements;

	__forceinline s_havok_world_collidable() : body(0), owner(0) {}
	s_havok_world_collidable(c_havok_referenced_object *shape, long broadphase_type)
		: body(shape), info(broadphase_type), owner(0)
	{
	}
};

/* c_havok_world_object separates the handle and property list. This constructor groups
   them in the collidable and takes the broad phase type from the description. */
class c_havok_world_shape_owner : public c_reference_object
{
public:
	/* The constructor retains the shape if present and reads the broad-phase type as a signed byte.
	   It then calls havok_world_object_apply_properties for the remaining settings. */
	c_havok_world_shape_owner(s_havok_world_object_description const *description);

	/* A query volume starts without a shape and uses broad-phase type 2. */
	__forceinline c_havok_world_shape_owner() : world(0) {}

	long world; /* Zero until the object joins a world. */
	s_havok_world_collidable collidable;

	/* Drop the shape reference before releasing the property array. If the last reference goes,
	   shapes in the map's tag data keep a count of one. Other shapes are destroyed. */
	virtual ~c_havok_world_shape_owner();
	virtual void *get_type_descriptor();
};

#endif
