// @flags /O2 /GL-
// A ray cast against a shape collection shares one hit record among all children the filter accepts.
// Timing marks bracket the whole cast when the timing buffer has room.
// The collection can build a temporary child shape in the local buffer.

#include "physlib_timer_marks.h"
#include "physlib_shape_collection.h"
#include "physlib_tree_commands.h"

// Returns true if the ray hits any child that the filter accepts.
// The cast continues after a hit, and every child gets the same hit record. Most shapes report a hit only up to the
// fraction already in it. A single sphere or capsule ignores that fraction and overwrites a closer hit.
// The key identifies the last child whose cast reports a hit.
// @retail 0x2fbb70
c_physlib_ray_test_result c_physlib_shape_collection::physlib_collection_cast_ray(s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *hit) const
{
	physlib_timer_try_append("TthkShapeCollection::castRay");
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	c_physlib_ray_test_result result;
	result.value = 0;
	if (ray->filter == 0)
	{
		for (long key = first_key(); key != NONE; key = next_key(key))
		{
			if (part(key, buffer)->cast_ray(ray, hit).value)
			{
				result.value = 1;
				hit->key = key;
			}
		}
	}
	else
	{
		for (long key = first_key(); key != NONE; key = next_key(key))
		{
			if (ray->filter->accepts(ray, this, key).value)
			{
				if (part(key, buffer)->cast_ray(ray, hit).value)
				{
					result.value = 1;
					hit->key = key;
				}
			}
		}
	}
	physlib_timer_try_append("Et");
	return result;
}
