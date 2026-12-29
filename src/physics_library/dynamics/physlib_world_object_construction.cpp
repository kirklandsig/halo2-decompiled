// @flags /O2 /GL-
// A new object starts outside the physics world with its broad phase type set.
// The broad phase searches for overlapping bounding boxes. The type tells it
// whether the object is an entity or a query volume.
// The object retains its collision shape, if supplied, until replacement or destruction.
#include "physlib_world_object.h"

// Initializes a world object outside the world and takes a reference to its shape if supplied.
// The owner pointer lets collision callbacks find the world object from its collidable body.
// @retail 0x30b340
c_physlib_world_object::c_physlib_world_object(c_physlib_referenced_object *shape, long broadphase_type)
	: world(0), body(shape), handle(broadphase_type)
{
	list.owner = this;
	if (shape)
	{
		shape->reference_count++;
	}
}
