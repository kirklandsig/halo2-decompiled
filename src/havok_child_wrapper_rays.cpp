// @flags /O2 /GL-
// Havok (third-party physics library): the ray queries of the shape that wraps one other shape. Both go on to
// the child.

#include "havok_bsp_rigid_body.h"

class c_havok_wrapped_ray_target;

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
		placement = body->range.placement;
	}

	__forceinline void set_shape(c_havok_wrapped_ray_target *child_shape)
	{
		key = parent->range.key;
		shape = child_shape;
	}
};

// The child as these queries see it. slot8 is its cast_ray and slot9 its collect_hit.
class c_havok_wrapped_ray_target
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7() = 0;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) = 0;
	virtual void collect_hit(void const *ray, const c_havok_wrapper_ray_body *child_body, void *collector) = 0;
};

// Forwards the ray test to the wrapped child shape.
// @retail 0x2fc080
c_havok_ray_test_result c_havok_child_shape_wrapper::cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const
{
	return target->cast_ray(ray, hit);
}

// Passes the ray on with a new side for the child, so that a hit is reported on the child as a part of the
// wrapper.
// @retail 0x2fc0a0
void c_havok_child_shape_wrapper::collect_hit(void const *ray, const s_shape_query_body *body, void *collector) const
{
	c_havok_wrapper_ray_body child_body(body);
	child_body.set_shape(target);
	target->collect_hit(ray, &child_body, collector);
}
