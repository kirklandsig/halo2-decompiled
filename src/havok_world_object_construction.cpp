// @flags /O2 /GL-
// Havok (third-party physics library): a reference-counted object's
// constructor: it takes a reference to the object it is given, and points
// its list's owner at itself.
#include "world_object_30b340.h"

// Retains a shape, initializes its broadphase type and links the property list back to the object.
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
