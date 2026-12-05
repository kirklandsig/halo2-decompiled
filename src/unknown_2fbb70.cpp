// @flags /O2 /GL-
// Havok (third-party physics library): a ray cast against a container of
// parts: every part (or every part a filter on the ray accepts) is cast
// against, and each hit records the part's key; bracketed by two marks in the
// timing stream.
#include "timer_mark_2ebc80.h"
#include "shape_collection_2fbcc0.h"

// what a cast fills in; the key of the part hit at +0x10
struct hit_2fbb70
{
	char unknown0[0x10];
	long key;
};

// @retail 0x2fbb70
answer_2fbb70 container_2fbcc0::function_2fbb70(ray_2fbb70 const *ray, hit_2fbb70 *hit) const
{
	timer_add_2ebc80("TthkShapeCollection::castRay");
	__declspec(align(16)) char buffer[0x100];
	answer_2fbb70 result;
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
