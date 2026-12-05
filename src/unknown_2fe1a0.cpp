// @flags /O2 /GL-
// Havok (third-party physics library): two queries passed on to the object
// held at +0x10.

#include "paired_shape.h"

typedef s_shape_query_body s_2fe1a0_input;

class class_2fe1a0_target;

// the body a query is built on: the shape it hit, its key, where it sits and
// the body it was made from
class c_2fe1a0_query
{
public:
	class_2fe1a0_target *shape;
	long key;
	long placement;
	const s_2fe1a0_input *parent;

	__forceinline c_2fe1a0_query(const s_2fe1a0_input *body)
	{
		parent = body;
		placement = body->range.field_4;
	}

	__forceinline void set_shape(class_2fe1a0_target *value)
	{
		key = parent->range.field_0;
		shape = value;
	}
};

class class_2fe1a0_target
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
	virtual void slot9(void const *a, const c_2fe1a0_query *query, void *c) = 0;
};

// @retail 0x2fe1a0
answer_2fbb70 c_pair_shape::cast_ray(ray_2fbb70 const *a, hit_2fbb70 *b) const
{
	return target->slot8(a, b);
}

// @retail 0x2fe1c0
void c_pair_shape::collect_hit(void const *a, const s_2fe1a0_input *input, void *c) const
{
	c_2fe1a0_query query(input);
	query.set_shape(target);
	target->slot9(a, &query, c);
}
