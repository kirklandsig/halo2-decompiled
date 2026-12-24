#ifndef WORLD_OBJECT_30B340_H
#define WORLD_OBJECT_30B340_H
// Havok (third-party physics library): a reference-counted object that keeps
// a reference to the object it is given and a list whose owner it is
// (constructor 0x30b340).
#include "reference_holder_30b3a0.h"

struct s_havok_world_object_properties
{
	long filter_key;
	void *owner;
	c_havok_object_property_array elements;

	s_havok_world_object_properties() : filter_key(0), owner(0) {}
	~s_havok_world_object_properties() { elements.release(); }
};

// The value is initialized before the two handle words are cleared.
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
	long owning_simulation;
	s_havok_collidable_body body;
	s_havok_broadphase_record handle;
	s_havok_world_object_properties list;

	c_havok_world_object(c_havok_referenced_object *object_, long value);
	virtual ~c_havok_world_object();
	virtual void *v3();
};

#endif
