/* A reference-counted object of the physics world. It holds a reference to its shape and owns a list
   of properties. The broad phase uses its handle to track overlaps with other objects. */

#ifndef PHYSLIB_WORLD_OBJECT_H
#define PHYSLIB_WORLD_OBJECT_H

#include "physlib_shape_owner.h"

/* Each world object owns its property array. Collision callbacks follow owner back to that object. */
struct s_physlib_world_object_properties
{
	long collision_filter; // Low five bits select the collision layer. Matching nonzero upper halves exclude a pair.
	void *owner;
	c_physlib_object_property_array elements;

	s_physlib_world_object_properties() : collision_filter(0), owner(0) {}
	~s_physlib_world_object_properties() { elements.release(); }
};

/* The wrapper sets the type before the box index and object ID are cleared to match the original's code. */
struct s_physlib_broadphase_type
{
	long value;

	s_physlib_broadphase_type(long broadphase_type) : value(broadphase_type) {}
};

/* The world assigns the object ID on insertion. s_physlib_broadphase_endpoint reads the
   same handle as unsigned words for sorting. Here the type wrapper sets the construction order. */
struct s_physlib_broadphase_record
{
	long sweep_box_index;
	long object_id;
	s_physlib_broadphase_type type; // 1 for an entity, 2 for a query volume.

	s_physlib_broadphase_record(long broadphase_type) : type(broadphase_type)
	{
		sweep_box_index = 0;
		object_id = 0;
	}
};

/* Entities and query volumes share this base. The world pointer is zero before insertion and after
   removal. Unlike c_physlib_world_shape_owner, this view constructs the handle separately and
   keeps the collision filter with the property list. */
class c_physlib_world_object : public c_reference_object
{
public:
	long world;
	s_physlib_collidable_body body;
	s_physlib_broadphase_record handle;
	s_physlib_world_object_properties list;

	/* Retain the shape, if supplied, until replacement or destruction. */
	c_physlib_world_object(c_physlib_referenced_object *shape, long broadphase_type);
	virtual ~c_physlib_world_object();

	/* This returns the class descriptor for the common base of entities and query volumes. */
	virtual void *get_type_descriptor();
};

#endif
