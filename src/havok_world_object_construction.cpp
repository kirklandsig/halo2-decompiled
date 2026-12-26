// @flags /O2 /GL-
// A new object starts outside the physics world with its broad phase type set.
// It retains its collision shape, if supplied, until the shape is replaced or the object is destroyed.
#include "havok_world_object.h"

// Initializes a world object outside the world and takes a reference to its shape if supplied.
// The owner pointer lets collision callbacks find the world object from its collidable body.
// @retail 0x30b340
c_havok_world_object::c_havok_world_object(c_havok_referenced_object *shape, long broadphase_type)
	: world(0), body(shape), handle(broadphase_type)
{
	list.owner = this;
	if (shape)
	{
		shape->reference_count++;
	}
}
