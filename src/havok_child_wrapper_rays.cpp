// @flags /O2 /GL-
// Havok (third-party physics library): the ray queries of the shape that wraps one other shape. Both go on to
// the child.

#include "havok_bsp_rigid_body.h"

class c_havok_wrapped_ray_target;

// The query body for the wrapped child. A query body names the shape under test, its key, its placement
// and the query body of its parent.
// The child inherits the wrapper's key and placement. Its parent points back to the wrapper's query body.
class c_havok_wrapper_ray_body
{
public:
	c_havok_wrapped_ray_target *shape;
	long key;
	long placement;
	const s_shape_query_body *parent;

	__forceinline c_havok_wrapper_ray_body(const s_shape_query_body *body)
	{
		parent = body;
		placement = body->key_and_placement.placement;
	}

	__forceinline void set_shape(c_havok_wrapped_ray_target *child_shape)
	{
		key = parent->key_and_placement.key;
		shape = child_shape;
	}
};

// Only the two ray methods need their full signatures here. The preceding slots follow
// c_shape_query_base in shape_query_base.h.
class c_havok_wrapped_ray_target
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_copy_name_slot() = 0;
	virtual void unused_set_name_slot() = 0;
	virtual void unused_get_type_descriptor_slot() = 0;
	virtual void unused_add_referenced_object_slot() = 0;
	virtual void unused_shape_kind_slot() = 0;
	virtual void unused_get_bounds_slot() = 0;
	virtual void unused_reach_slot() = 0;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) = 0;
	virtual void collect_hit(void const *ray, const c_havok_wrapper_ray_body *child_body, void *collector) = 0;
};

// Tests the ray against the wrapped child and returns a nonzero result byte if it hits.
// The child writes the hit into the supplied record.
// @retail 0x2fc080
c_havok_ray_test_result c_havok_child_shape_wrapper::cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
{
	return target->cast_ray(ray, hit);
}

// Tests the ray against the wrapped child, which reports its hits to the collector.
// The child gets a new query body. Its parent points to the wrapper's
// query body, so a hit identifies the child as part of the wrapper.
// @retail 0x2fc0a0
void c_havok_child_shape_wrapper::collect_hit(void const *ray, const s_shape_query_body *body, void *collector) const
{
	c_havok_wrapper_ray_body child_body(body);
	child_body.set_shape(target);
	target->collect_hit(ray, &child_body, collector);
}
