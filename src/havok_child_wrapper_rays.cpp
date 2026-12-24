// @flags /O2 /GL-
// Havok (third-party physics library): the ray queries of the shape that wraps one other shape. Both go on to
// the child.

#include "havok_bsp_rigid_body.h"

typedef s_shape_query_body s_2fc080_input;

class c_havok_wrapped_ray_target;

// The side of a query that stands for the child: the child's shape, the key and the placement of the
// wrapper's side, and that side as its parent.
class c_havok_wrapper_ray_body
{
public:
	c_havok_wrapped_ray_target *shape;
	long key;
	long placement;
	const s_2fc080_input *parent;

	__forceinline c_havok_wrapper_ray_body(const s_2fc080_input *body)
	{
		parent = body;
		placement = body->range.placement;
	}

	__forceinline void set_shape(c_havok_wrapped_ray_target *value)
	{
		key = parent->range.key;
		shape = value;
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
	virtual c_havok_ray_test_result slot8(s_havok_shape_ray_input const *a, s_havok_collection_ray_hit *b) = 0;
	virtual void slot9(void const *a, const c_havok_wrapper_ray_body *query, void *c) = 0;
};

// @retail 0x2fc080
c_havok_ray_test_result c_havok_child_shape_wrapper::cast_ray(s_havok_shape_ray_input const *a, s_havok_collection_ray_hit *b) const
{
	return target->slot8(a, b);
}

// Passes the ray on with a new side for the child, so that a hit is reported on the child as a part of the
// wrapper.
// @retail 0x2fc0a0
void c_havok_child_shape_wrapper::collect_hit(void const *a, const s_2fc080_input *input, void *c) const
{
	c_havok_wrapper_ray_body query(input);
	query.set_shape(target);
	target->slot9(a, &query, c);
}
