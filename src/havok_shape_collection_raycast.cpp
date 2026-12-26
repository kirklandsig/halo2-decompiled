// @flags /O2 /GL-
// A ray cast against a shape collection shares one hit record among all children the filter accepts.
// Timing marks bracket the whole cast.

#include "havok_timer_marks.h"
#include "havok_shape_collection.h"

// The hit record stores the child key at offset 0x10.
struct s_havok_collection_ray_hit
{
	char unknown0[0x10];
	long key;
};

// The cast continues after a hit. The key identifies the last child whose cast reports a hit.
// @retail 0x2fbb70
c_havok_ray_test_result c_havok_shape_collection::havok_collection_cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
{
	havok_timer_try_append("TthkShapeCollection::castRay");
	__declspec(align(16)) char buffer[0x100];
	c_havok_ray_test_result result;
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
	havok_timer_try_append("Et");
	return result;
}
