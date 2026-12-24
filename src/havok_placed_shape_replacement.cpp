// @flags /O2 /GL-
// Havok (third-party physics library): an object placed by a transform given
// another shape: it takes a reference to the new one and drops the old one,
// and in a world its bounds are brought up to date.
#include "placed_shape_312800.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_replaced_shape
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Retains the replacement shape, releases the old one and refreshes overlaps if the volume is in a world.
// @retail 0x30b780
void c_havok_placed_query_shape::havok_placed_shape_replace(c_havok_query_volume_shape *shape)
{
	shape->reference_count++;
	shape_kind = shape->slot_5();
	c_havok_referenced_object *old = body.shape;
	if (--old->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
			((c_havok_replaced_shape *)old)->destroy(1);
		}
	}
	body.shape = shape;
	if (owning_simulation)
	{
		s_havok_query_volume_bounds bounds;
		shape->get_bounds(transform, ((s_havok_volume_overlap_world *)owning_simulation)->tolerance->value, &bounds);
		havok_volume_update_overlaps(&bounds);
	}
}
