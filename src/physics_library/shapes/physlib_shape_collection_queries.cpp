// @flags /O2 /GL-
// A shape collection combines child bounds and projections and passes ray hits to a collector.
// Timing marks bracket each query when the timing buffer has room.
// Each query reuses a local buffer for children that the collection builds on request.

#include "physlib_timer_marks.h"
#include "physlib_shape_collection.h"
#include "physlib_tree_commands.h"

// A child inherits its parent's placement and links back to it so a hit identifies the full path.
struct s_physlib_collection_ray_body
{
	void const *shape;
	long key;
	long placement;
	s_physlib_collection_ray_body const *parent;
};

// Combine the children's transformed boxes into one box. Each child receives the requested tolerance.
// An empty collection has both corners at the origin. The first child sets the initial box
// and is queried again in the merge loop to match the original's code.
// @retail 0x2fbcc0
void c_physlib_shape_collection::get_bounds(__m128 const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
{
	physlib_timer_try_append("TthkShapeCollection::getAabb");
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	s_physlib_shape_collection_bounds bounds;
	out->lower = _mm_setzero_ps();
	out->upper = _mm_setzero_ps();
	long key = first_key();
	if (key != NONE)
	{
		part(key, buffer)->bounds(transform, tolerance, out);
		do
		{
			part(key, buffer)->bounds(transform, tolerance, &bounds);
			// The aligned load takes a pointer to the first float of the lower corner.
			out->lower = _mm_min_ps(_mm_load_ps((float const *)&out->lower), bounds.lower);
			out->upper = _mm_max_ps(out->upper, bounds.upper);
			key = next_key(key);
		}
		while (key != NONE);
	}
	physlib_timer_try_append("Et");
}

// Gives the greatest reach of any child along the direction.
// An empty collection returns the most negative finite float.
// @retail 0x2fbdc0
float c_physlib_shape_collection::physlib_collection_get_maximum_projection(__m128 const *direction) const
{
	physlib_timer_try_append("TthkShapeCollection::getMaximumProjection");
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	float best = -k_real_max;
	for (long key = first_key(); key != NONE; key = next_key(key))
	{
		float const reach = part(key, buffer)->reach(direction);
		best = best > reach ? best : reach;
	}
	physlib_timer_try_append("Et");
	return best;
}

// Cast the ray against every child that passes the optional filter.
// Each child reports hits directly to the same collector.
// Its body carries the child key and links back to the parent.
// @retail 0x2fbe90
void c_physlib_shape_collection::physlib_collection_collect_ray_hits(s_physlib_collection_ray_input const *ray, s_physlib_collection_ray_body const *body, void *collector) const
{
	physlib_timer_try_append("TthkShapeCollection::castRay");
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	s_physlib_collection_ray_body part_body;
	if (ray->filter == 0)
	{
		for (long key = first_key(); key != NONE; key = next_key(key))
		{
			c_physlib_collection_child_shape const *shape = part(key, buffer);
			part_body.parent = body;
			part_body.placement = body->placement;
			part_body.shape = shape;
			part_body.key = key;
			shape->cast_ray(ray, &part_body, collector);
		}
	}
	else
	{
		for (long key = first_key(); key != NONE; key = next_key(key))
		{
			if (ray->filter->accepts(ray, this, key).value)
			{
				c_physlib_collection_child_shape const *shape = part(key, buffer);
				part_body.parent = body;
				part_body.placement = body->placement;
				part_body.shape = shape;
				part_body.key = key;
				shape->cast_ray(ray, &part_body, collector);
			}
		}
	}
	physlib_timer_try_append("Et");
}
