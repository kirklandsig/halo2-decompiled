// A world object stores broad-phase information and key-value properties.
// If it has a collision shape, it holds a reference to that shape.

#ifndef HAVOK_SHAPE_OWNER_H
#define HAVOK_SHAPE_OWNER_H
#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"
#include "havok_world_object_descriptions.h"
#include "havok_collidable_body.h"

struct s_havok_world_object_property
{
	long field_0;
	long field_4;
};

// The allocator takes back owned blocks of eight-byte properties under tag 0x12.
class c_havok_object_property_array
{
public:
	s_havok_world_object_property *data;
	long size;
	union { long capacity_and_flags; unsigned long capacity; };

	c_havok_object_property_array() : data(0), size(0), capacity(0x80000000) {}
	void release();
};

struct s_havok_owned_property_array : public c_havok_object_property_array
{
	~s_havok_owned_property_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			s_havok_world_object_property *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_world_object_property), 0x12);
		}
	}
};

struct s_havok_broadphase_filter_info
{
	long sweep_box_index;
	long object_id;
	long type;
	long filter;

	__forceinline s_havok_broadphase_filter_info() : sweep_box_index(0), object_id(0), type(2), filter(0) {}
	explicit s_havok_broadphase_filter_info(long value) : sweep_box_index(0), type(value)
	{
		object_id = 0;
		filter = 0;
	}
};

// The owner pointer leads from the collision body back to the world object.
struct s_havok_world_collidable
{
	s_havok_collidable_body body;
	s_havok_broadphase_filter_info info;
	void *owner;
	s_havok_owned_property_array elements;

	__forceinline s_havok_world_collidable() : body(0), owner(0) {}
	s_havok_world_collidable(c_havok_referenced_object *shape, long value)
		: body(shape), info(value), owner(0)
	{
	}
};

class c_havok_world_shape_owner : public c_reference_object
{
public:
	// The constructor retains the shape if present and reads the broad-phase type as a signed byte.
	// It then calls havok_world_object_apply_properties for the remaining settings.
	c_havok_world_shape_owner(s_havok_world_object_description const *description);

	// A query volume starts without a shape and uses broad-phase type 2.
	__forceinline c_havok_world_shape_owner() : world(0) {}

	long world;
	s_havok_world_collidable collidable;

	virtual ~c_havok_world_shape_owner();
	virtual void *get_type_descriptor();
};

#endif
