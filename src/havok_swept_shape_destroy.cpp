// @flags /O2 /GL- /GX
// Destroying a swept shape releases its reference to the child shape.
#include "havok_swept_shape.h"
#include "havok_reference.h"

class c_havok_shape_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0; // The deleting destructor.
};

// Releases the child. The reference_count read through c_havok_referenced_object is the same
// count the child inherits from c_sized_reference.
// A cached child keeps one reference even when the wrapper releases the last one.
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
			// Calling the first virtual method directly skips the null check that delete adds.
			((c_havok_shape_deletion_view *)object)->destroy(k_havok_destroy_free_storage_flag);
		}
	}
}
