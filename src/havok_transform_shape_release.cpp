// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object that holds a reference to
// another destroys it when it holds the last reference.
#include "child_transform.h"

class c_havok_deletable_child
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// @retail 0x2de7b0
c_child_transform::~c_child_transform()
{
	c_havok_reference_counted *object = child;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		// the deleting destructor, first in the vtable, without the null test
		// `delete` adds
		((c_havok_deletable_child *)object)->destroy(1);
	}
}
