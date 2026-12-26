// @flags /O2 /GL-
// Havok checks an object's type and its parent types to decide how to add it to the physics world.

#include "havok_world_object_dispatch.h"

class c_havok_typed_object
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual c_havok_type_chain_entry *get_first() = 0;
};

// A match requires the same descriptor address. The search includes the object's own type.
// @retail 0x2d9710
s_havok_type_check_result c_havok_type_check::is_in(c_havok_typed_object *owner) const
{
	for (c_havok_type_chain_entry *link = owner->get_first(); link; link = link->parent)
	{
		if (link == this)
		{
			return s_havok_type_check_result(true);
		}
	}
	return s_havok_type_check_result(false);
}
