// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding an array of
// referenced children lets go of each child, then frees the array.
#include "physics_shape_list.h"

class c_havok_list_child_destructor
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// @retail 0x2fc420
c_physics_shape_list::~c_physics_shape_list()
{
	for (long i = 0; i < children.size; i++)
	{
		c_havok_referenced_object *child = children.data[i].object;
		child->reference_count--;
		if (child->reference_count == 0)
		{
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
			((c_havok_list_child_destructor *)child)->destroy(1);
		}
	}
}
