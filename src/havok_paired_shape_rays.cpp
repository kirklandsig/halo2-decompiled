// @flags /O2 /GL-
// Havok (third-party physics library): two queries passed on to the object
// held at +0x10.

#include "paired_shape.h"

typedef s_shape_query_body s_2fe1a0_input;

class c_havok_pair_ray_target;

// the body a query is built on: the shape it hit, its key, where it sits and
// the body it was made from
class c_havok_pair_ray_body
{
public:
	c_havok_pair_ray_target *shape;
	long key;
	long placement;
	const s_2fe1a0_input *parent;

	__forceinline c_havok_pair_ray_body(const s_2fe1a0_input *body)
	{
		parent = body;
		placement = body->range.placement;
	}

	__forceinline void set_shape(c_havok_pair_ray_target *value)
	{
		key = parent->range.key;
		shape = value;
	}
};

class c_havok_pair_ray_target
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
	virtual void slot9(void const *a, const c_havok_pair_ray_body *query, void *c) = 0;
};

// @retail 0x2fe1a0
c_havok_ray_test_result c_pair_shape::cast_ray(s_havok_shape_ray_input const *a, s_havok_collection_ray_hit *b) const
{
	return target->slot8(a, b);
}

// @retail 0x2fe1c0
void c_pair_shape::collect_hit(void const *a, const s_2fe1a0_input *input, void *c) const
{
	c_havok_pair_ray_body query(input);
	query.set_shape(target);
	target->slot9(a, &query, c);
}
