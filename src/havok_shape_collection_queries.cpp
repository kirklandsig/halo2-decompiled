// @flags /O2 /GL-
// Havok (third-party physics library): a container of parts: its bounding
// box and its furthest reach along a direction, gathered over its parts,
// each bracketed by two marks in the timing stream.
#include "havok_timer_marks.h"
#include "havok_shape_collection.h"

// one side of a query: a shape, the key of the part concerned, a value
// passed on to parts, and the side it is a part of
struct s_havok_collection_ray_body
{
	void const *shape;
	long key;
	long placement;
	s_havok_collection_ray_body const *parent;
};

// the box around every part's box: the first part's box, then every part's
// box merged in (zero when there are no parts)
// @retail 0x2fbcc0
void c_havok_shape_collection::get_bounds(__m128 const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
{
	havok_timer_try_append("TthkShapeCollection::getAabb");
	__declspec(align(16)) char buffer[0x100];
	s_havok_shape_collection_bounds bounds;
	out->lower = _mm_setzero_ps();
	out->upper = _mm_setzero_ps();
	long key = first_key();
	if (key != -1)
	{
		part(key, buffer)->bounds(transform, tolerance, out);
		do
		{
			part(key, buffer)->bounds(transform, tolerance, &bounds);
			out->lower = _mm_min_ps(_mm_load_ps((float const *)&out->lower), bounds.lower);
			out->upper = _mm_max_ps(out->upper, bounds.upper);
			key = next_key(key);
		}
		while (key != -1);
	}
	havok_timer_try_append("Et");
}

// the largest reach of any part
// @retail 0x2fbdc0
float c_havok_shape_collection::havok_collection_get_maximum_projection(__m128 const *direction) const
{
	havok_timer_try_append("TthkShapeCollection::getMaximumProjection");
	__declspec(align(16)) char buffer[0x100];
	float best = -3.40282347e+38f;
	for (long key = first_key(); key != -1; key = next_key(key))
	{
		float const reach = part(key, buffer)->reach(direction);
		best = best > reach ? best : reach;
	}
	havok_timer_try_append("Et");
	return best;
}

// a ray cast against every part (or every part a filter on the ray
// accepts), each described as a part of the body, hits going to a collector
// @retail 0x2fbe90
void c_havok_shape_collection::havok_collection_collect_ray_hits(s_havok_collection_ray_input const *ray, s_havok_collection_ray_body const *body, void *collector) const
{
	havok_timer_try_append("TthkShapeCollection::castRay");
	__declspec(align(16)) char buffer[0x100];
	s_havok_collection_ray_body part_body;
	if (ray->filter == 0)
	{
		for (long key = first_key(); key != -1; key = next_key(key))
		{
			c_havok_collection_child_shape const *shape = part(key, buffer);
			part_body.parent = body;
			part_body.placement = body->placement;
			part_body.shape = shape;
			part_body.key = key;
			shape->cast_ray(ray, &part_body, collector);
		}
	}
	else
	{
		for (long key = first_key(); key != -1; key = next_key(key))
		{
			if (ray->filter->accepts(ray, this, key).value)
			{
				c_havok_collection_child_shape const *shape = part(key, buffer);
				part_body.parent = body;
				part_body.placement = body->placement;
				part_body.shape = shape;
				part_body.key = key;
				shape->cast_ray(ray, &part_body, collector);
			}
		}
	}
	havok_timer_try_append("Et");
}
