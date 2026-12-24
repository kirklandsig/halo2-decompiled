// @flags /O2 /GL-
// Havok (third-party physics library): two queries passed on to the object
// held at +0xc.

#include "unknown_1c3b70.h"

typedef s_shape_query_body s_2fc080_input;

class class_2fc080_target;

// the body a query is built on: the shape it hit, its key, where it sits and
// the body it was made from
class c_2fc080_query
{
public:
	class_2fc080_target *shape;
	long key;
	long placement;
	const s_2fc080_input *parent;

	__forceinline c_2fc080_query(const s_2fc080_input *body)
	{
		parent = body;
		placement = body->range.field_4;
	}

	__forceinline void set_shape(class_2fc080_target *value)
	{
		key = parent->range.field_0;
		shape = value;
	}
};

class class_2fc080_target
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
	virtual answer_2fbb70 slot8(ray_2fbb70 const *a, hit_2fbb70 *b) = 0;
	virtual void slot9(void const *a, const c_2fc080_query *query, void *c) = 0;
};

// @retail 0x2fc080
answer_2fbb70 c_1c5910::cast_ray(ray_2fbb70 const *a, hit_2fbb70 *b) const
{
	return target->slot8(a, b);
}

// @retail 0x2fc0a0
void c_1c5910::collect_hit(void const *a, const s_2fc080_input *input, void *c) const
{
	c_2fc080_query query(input);
	query.set_shape(target);
	target->slot9(a, &query, c);
}
