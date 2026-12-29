// @flags /O2 /GL-
// Replacing the shape of a query volume updates its bounds and overlaps if it belongs to a world.
#include "placed_query_shape.h"
#include "physlib_reference.h"

class c_physlib_replaced_shape
{
public:
	virtual void destroy(unsigned int free_storage_flags) = 0;
};

// Replaces the volume's collision shape and records its kind. If the volume belongs to a world,
// it sends the new bounds to the broad phase and updates overlaps. The volume's bounds field stays unchanged.
// Taking the new reference first keeps the shape alive even if it replaces itself.
// A shape in the loaded map's tag data is never freed. If the volume held its last reference,
// the count goes back to one.
// @retail 0x30b780
void c_physlib_placed_query_volume::physlib_placed_shape_replace(c_physlib_query_volume_shape *shape)
{
	shape->reference_count++;
	shape_kind = shape->shape_kind();
	c_physlib_referenced_object *old = body.shape;
	if (--old->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			// Calling the deleting destructor directly skips the null check to match the original code. The old shape
			// has already been dereferenced.
			((c_physlib_replaced_shape *)old)->destroy(/* free_storage_flags */ 1);
		}
	}
	body.shape = shape;
	if (world)
	{
		s_physlib_query_volume_bounds bounds;
		shape->get_bounds(transform, ((s_physlib_volume_overlap_world *)world)->tolerance->value, &bounds);
		physlib_volume_update_overlaps(&bounds);
	}
}
