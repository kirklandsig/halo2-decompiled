#ifndef HAVOK_SWEPT_CHILD_REFERENCE_H
#define HAVOK_SWEPT_CHILD_REFERENCE_H
// A swept shape holds a reference to its child until destruction. The deleting destructor
// returns the wrapper's storage to the allocator with tag 0x22.
#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"

class c_havok_swept_child_reference : public c_reference_object
{
public:
	char field_8[0x30 - 8];
	c_havok_referenced_object *field_30;

	virtual ~c_havok_swept_child_reference();

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_sized_reference *)object)->flags, 0x22);
	}
};

#endif
