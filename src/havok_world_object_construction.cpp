// @flags /O2 /GL-
// A new object starts outside the physics world with its broad phase type set.
// It retains its collision shape, if supplied, until the shape is replaced or the object is destroyed.
#include "havok_world_object.h"

// The owner pointer lets collision callbacks find the world object from its collidable body.
// @retail 0x30b340
c_havok_world_object::c_havok_world_object(c_havok_referenced_object *object_, long value)
	: owning_simulation(0), body(object_), handle(value)
{
	list.owner = this;
	if (object_)
	{
		object_->reference_count++;
	}
}
