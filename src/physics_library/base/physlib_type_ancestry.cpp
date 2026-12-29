// @flags /O2 /GL-
// The physics library checks an object's type and its parent types to decide how to add it to the physics world.

#include "physlib_world_object_dispatch.h"

// Only the descriptor lookup is called here. The first three slots stand in for the base methods.
class c_physlib_typed_object
{
public:
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual c_physlib_type_chain_entry *get_type_descriptor() = 0;
};

// Returns true if this descriptor describes the object's own type or any of its parent types.
// The search compares descriptor addresses.
// @retail 0x2d9710
s_physlib_type_check_result c_physlib_type_check::is_in(c_physlib_typed_object *object) const
{
	for (c_physlib_type_chain_entry *link = object->get_type_descriptor(); link; link = link->parent)
	{
		if (link == this)
		{
			return s_physlib_type_check_result(true);
		}
	}
	return s_physlib_type_check_result(false);
}
