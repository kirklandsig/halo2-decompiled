// @flags /O2 /GL- /GX
// A physics shape list drops its reference to each child before the array releases any storage it owns.
#include "physics_shape_list.h"
#include "physlib_shape_list_agent.h"

class c_physlib_list_child_destructor
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// @retail 0x2fc420
c_physics_shape_list::~c_physics_shape_list()
{
	// Every slot must hold a child here, even though physlib_shape_list_set_children skips null inputs.
	for (long i = 0; i < children.size; i++)
	{
		c_physlib_referenced_object *child = children.data[i].object;
		child->reference_count--;
		if (child->reference_count == 0)
		{
			// The first virtual slot invokes the deleting destructor without a null check.
			((c_physlib_list_child_destructor *)child)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
}
