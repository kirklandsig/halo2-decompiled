// @flags /O2 /GL-
// Havok (third-party physics library): two queries passed on to the object
// held at +0x30.

#include "child_shape_2dbfc0.h"

class class_2dbe90_target;

// the body a query is built on: the shape it hit, its key, where it sits and
// the body it was made from
class c_2dbe90_query
{
public:
	class_2dbe90_target *shape;
	long key;
	long placement;
	const s_2dbe90_input *parent;

	__forceinline c_2dbe90_query(const s_2dbe90_input *body)
	{
		parent = body;
		placement = body->range.field_4;
	}

	__forceinline void set_shape(class_2dbe90_target *value)
	{
		key = parent->range.field_0;
		shape = value;
	}
};

class class_2dbe90_target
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
	virtual s_2dbe90_result slot8(long a, long b) = 0;
	virtual void slot9(long a, const c_2dbe90_query *query, long c) = 0;
};

// @retail 0x2dbe90
s_2dbe90_result c_2dbfc0::cast_ray(long a, long b)
{
	return ((class_2dbe90_target *)child)->slot8(a, b);
}

// @retail 0x2dbeb0
void c_2dbfc0::slot_16(long a, const s_2dbe90_input *input, long c)
{
	c_2dbe90_query query(input);
	query.set_shape((class_2dbe90_target *)child);
	((class_2dbe90_target *)child)->slot9(a, &query, c);
}
