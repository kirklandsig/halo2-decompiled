// @flags /O2 /GL- /GX
// Destroying a swept shape releases its reference to the child shape.
#include "physlib_swept_shape.h"
#include "physlib_reference.h"

class c_physlib_shape_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0; // The deleting destructor.
};

// Releases the child and deletes it when its reference count reaches zero.
// A child stored in the loaded map's tag data is not deleted. It keeps one reference even when the
// wrapper releases the last one.
// @retail 0x2dbc40
c_physlib_swept_shape::~c_physlib_swept_shape()
{
	c_physlib_typed_rounded_shape_base *object = child;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// Calling the first virtual method directly skips the null check that delete adds.
			((c_physlib_shape_deletion_view *)object)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
}
