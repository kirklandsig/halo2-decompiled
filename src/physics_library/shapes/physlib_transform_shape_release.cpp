// @flags /O2 /GL- /GX
// Destroying a transform shape releases its child and destroys it if this was the last reference.

#include "child_transform.h"

class c_physlib_deletable_child
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// @retail 0x2de7b0
c_child_transform::~c_child_transform()
{
	c_physlib_reference_counted *object = child;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		// Calling the first virtual slot directly skips the null check that delete would add.
		// Flag 1 tells the destructor to free the child's storage too.
		((c_physlib_deletable_child *)object)->destroy(1);
	}
}
