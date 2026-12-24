// @flags /O2 /GL-
// Havok (third-party physics library): a ray cast against a container of
// parts: every part (or every part a filter on the ray accepts) is cast
// against, and each hit records the part's key; bracketed by two marks in the
// timing stream.
#include "timer_mark_2ebc80.h"
#include "shape_collection_2fbcc0.h"

// what a cast fills in; the key of the part hit at +0x10
struct s_havok_collection_ray_hit
{
	char unknown0[0x10];
	long key;
};

// Casts a ray against eligible children and records the key of the child that updates the hit.
// @retail 0x2fbb70
c_havok_ray_test_result c_havok_shape_collection::havok_collection_cast_ray(ray_2fbb70 const *ray, s_havok_collection_ray_hit *hit) const
{
	timer_add_2ebc80("TthkShapeCollection::castRay");
	__declspec(align(16)) char buffer[0x100];
	c_havok_ray_test_result result;
	result.value = 0;
	if (ray->filter == 0)
	{
		for (long key = first_key(); key != -1; key = next_key(key))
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
		for (long key = first_key(); key != -1; key = next_key(key))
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
	timer_add_2ebc80("Et");
	return result;
}
