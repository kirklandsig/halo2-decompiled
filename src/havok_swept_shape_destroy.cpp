// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object that holds a reference to
// another lets go of it when it is destroyed.
#include "child_shape_2dbfc0.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_shape_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Wraps a child shape and extends its bounds along the motion of the owning body.
// @retail 0x2dbc40
c_havok_swept_shape::~c_havok_swept_shape()
{
	c_havok_referenced_object *object = (c_havok_referenced_object *)child;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
			((c_havok_shape_deletion_view *)object)->destroy(1);
		}
	}
}
