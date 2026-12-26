/* A swept shape holds its child until the wrapper is destroyed. */

#ifndef HAVOK_SWEPT_CHILD_REFERENCE_H
#define HAVOK_SWEPT_CHILD_REFERENCE_H

#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"

/* Only the child reference of c_havok_swept_shape is visible through this view. */
class c_havok_swept_child_reference : public c_reference_object
{
public:
	enum { k_shape_tag = 0x22 };

	char field_8[0x30 - 8];
	c_havok_referenced_object *child;

	virtual ~c_havok_swept_child_reference();

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_sized_reference *)object)->flags, k_shape_tag);
	}
};

#endif
