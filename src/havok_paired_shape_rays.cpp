// @flags /O2 /GL-
// A paired shape sends ray tests and hit collection to its second shape.

#include "paired_shape.h"

// The child query keeps the parent body, its placement and its shape key.
class c_havok_pair_ray_body
{
public:
	c_havok_pair_ray_target *shape;
	long key;
	long placement;
	const s_shape_query_body *parent;

	__forceinline c_havok_pair_ray_body(const s_shape_query_body *body)
	{
		parent = body;
		placement = body->key_and_placement.placement;
	}

	__forceinline void set_shape(c_havok_pair_ray_target *ray_target)
	{
		key = parent->key_and_placement.key;
		shape = ray_target;
	}
};

// Only the two ray methods are called through this view of the shape.
// Slots 0 through 4 stand for the destructor, copy_name, set_name, get_type_descriptor
// and add_referenced_object. Slots 5 through 7 stand for shape_kind, get_bounds and reach.
class c_havok_pair_ray_target
{
public:
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual void get_type_descriptor_slot() = 0;
	virtual void add_referenced_object_slot() = 0;
	virtual void shape_kind_slot() = 0;
	virtual void get_bounds_slot() = 0;
	virtual void reach_slot() = 0;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) = 0;
	virtual void collect_hit(void const *ray, const c_havok_pair_ray_body *query, void *collector) = 0;
};

// Returns a nonzero result if the ray hits the second shape.
// The ray test skips the bounding shape.
// @retail 0x2fe1a0
c_havok_ray_test_result c_pair_shape::cast_ray(
	s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
{
	return target->cast_ray(ray, hit);
}

// Sends the ray to the second shape, which reports its hits to the collector. The second shape gets a body record of
// its own. Reports hits through a child body linked to the original pair.
// @retail 0x2fe1c0
void c_pair_shape::collect_hit(void const *ray, const s_shape_query_body *body, void *collector) const
{
	c_havok_pair_ray_body query(body);
	query.set_shape(target);
	target->collect_hit(ray, &query, collector);
}
