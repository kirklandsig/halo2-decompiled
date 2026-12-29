/* A world object is the common base of entities and query volumes. c_physlib_world_shape_owner, at the end, is the
   whole object. The broad phase searches for objects whose bounding boxes overlap.
   The broad phase uses the object's handle to track possible overlaps.
   The object also stores an array of key-value properties.
   If it has a collision shape, it holds a reference to that shape. */

#ifndef PHYSLIB_SHAPE_OWNER_H
#define PHYSLIB_SHAPE_OWNER_H

#include "counted_reference_objects.h"
#include "physlib_referenced_objects.h"
#include "physlib_world_object_descriptions.h"
#include "physlib_collidable_body.h"

/* The broad-phase type of a query volume. A rigid body has type 1, _physlib_collidable_kind_rigid_body. */
enum { k_physlib_broadphase_volume_kind = 2 };

/* The array of an object's properties. Size and capacity count elements.
   The high bit of capacity_and_flags marks storage that the array does not own. */
class c_physlib_object_property_array
{
public:
	s_physlib_description_property *data;
	long size;
	long capacity_and_flags;

	c_physlib_object_property_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}

	/* Frees the storage if the array owns it. The array fields stay unchanged. */
	void release();
};

/* A world object releases its property storage on destruction. */
struct s_physlib_owned_property_array : public c_physlib_object_property_array
{
	~s_physlib_owned_property_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			s_physlib_description_property *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) *
					sizeof(s_physlib_description_property),
				k_physlib_array_block_tag);
		}
	}
};

/* An object's broad-phase handle (sweep box index, object ID and type) and its collision filter.
   The first three words match s_physlib_broadphase_record. This view also includes the filter
   that follows the handle and initializes the type directly.
   Contact callbacks read these fields on the root through s_contact_body_view in contact_shape.h. */
struct s_physlib_broadphase_filter_info
{
	long sweep_box_index;
	long object_id;
	long type;
	long collision_filter; /* Collision key. The low five bits select a layer. Equal nonzero upper halves exclude a pair. */

	__forceinline s_physlib_broadphase_filter_info() : sweep_box_index(0), object_id(0),
		type(k_physlib_broadphase_volume_kind), collision_filter(0) {}
	explicit s_physlib_broadphase_filter_info(long broadphase_type) : sweep_box_index(0), type(broadphase_type)
	{
		object_id = 0;
		collision_filter = 0;
	}
};

/* The owner pointer leads from the collision body back to the world object. */
struct s_physlib_world_collidable
{
	s_physlib_collidable_body body;
	s_physlib_broadphase_filter_info info;
	void *owner;

	__forceinline s_physlib_world_collidable() : body(0), owner(0) {}
	s_physlib_world_collidable(c_physlib_referenced_object *shape, long broadphase_type)
		: body(shape), info(broadphase_type), owner(0)
	{
	}
};

/* A world object view that groups the broad-phase handle, filter and owner inside collidable.
   c_physlib_world_object in physlib_world_object.h separates the handle and keeps the filter and owner with
   the property list instead. The description constructor takes the broad-phase type from the description. */
class c_physlib_world_shape_owner : public c_reference_object
{
public:
	/* The constructor retains the shape if present and reads the broad-phase type as a signed byte.
	   It then calls physlib_world_object_apply_properties for the remaining settings. */
	c_physlib_world_shape_owner(s_physlib_world_object_description const *description);

	/* Initializes a shape owner outside any world with no shape, as used by a query volume.
	   Sets the broad-phase type to k_physlib_broadphase_volume_kind (2). */
	__forceinline c_physlib_world_shape_owner() : world(0) {}

	long world; /* Zero until the object joins a world. */
	s_physlib_world_collidable collidable;
	s_physlib_owned_property_array properties;

	/* Drops the shape reference before the property array is released. A shape that loses its last reference
	   is destroyed, except one in the map's tag data, which keeps a count of one. */
	virtual ~c_physlib_world_shape_owner();
	virtual void *get_type_descriptor();
};

#endif
