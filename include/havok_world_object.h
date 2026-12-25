// A reference-counted Havok world object holds a reference to its shape and owns a list of properties.
// The broad phase uses its handle to track overlaps with other objects.

#ifndef HAVOK_WORLD_OBJECT_H
#define HAVOK_WORLD_OBJECT_H

#include "havok_shape_owner.h"

struct s_havok_world_object_properties
{
	long filter_key;
	void *owner;
	c_havok_object_property_array elements;

	s_havok_world_object_properties() : filter_key(0), owner(0) {}
	~s_havok_world_object_properties() { elements.release(); }
};

// The wrapper sets the type before the box index and object ID are cleared to match the original's code.
struct s_havok_broadphase_type
{
	long value;
	s_havok_broadphase_type(long initial) : value(initial) {}
};

struct s_havok_broadphase_record
{
	long box_index;
	long object_id;
	s_havok_broadphase_type value;

	s_havok_broadphase_record(long initial) : value(initial)
	{
		box_index = 0;
		object_id = 0;
	}
};

class c_havok_world_object : public c_reference_object
{
public:
	long world;
	s_havok_collidable_body body;
	s_havok_broadphase_record handle;
	s_havok_world_object_properties list;

	c_havok_world_object(c_havok_referenced_object *object_, long value);
	virtual ~c_havok_world_object();

	// This returns the class descriptor for the common base of entities and query volumes.
	virtual void *get_type_descriptor();
};

#endif
