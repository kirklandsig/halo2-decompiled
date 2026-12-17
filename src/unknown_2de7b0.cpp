// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object that holds a reference to
// another destroys it when it holds the last reference.
#include "child_transform.h"

class deletable_2de7b0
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
		((deletable_2de7b0 *)object)->destroy(1);
	}
}
