// @flags /O2 /GL-
// Havok (third-party physics library): two queries passed on to the object
// held at +0x30.

#include "child_shape_2dbfc0.h"

class c_havok_ray_target_shape;

// the body a query is built on: the shape it hit, its key, where it sits and
// the body it was made from
class c_havok_child_shape_query
{
public:
	c_havok_ray_target_shape *shape;
	long key;
	long placement;
	const s_havok_swept_ray_body *parent;

	__forceinline c_havok_child_shape_query(const s_havok_swept_ray_body *body)
	{
		parent = body;
		placement = body->range.field_4;
	}

	__forceinline void set_shape(c_havok_ray_target_shape *value)
	{
		key = parent->range.field_0;
		shape = value;
	}
};

class c_havok_ray_target_shape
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
	virtual s_havok_swept_ray_result slot8(long a, long b) = 0;
	virtual void slot9(long a, const c_havok_child_shape_query *query, long c) = 0;
};

// @retail 0x2dbe90
s_havok_swept_ray_result c_havok_swept_shape::cast_ray(long a, long b)
{
	return ((c_havok_ray_target_shape *)child)->slot8(a, b);
}

// @retail 0x2dbeb0
void c_havok_swept_shape::slot_16(long a, const s_havok_swept_ray_body *input, long c)
{
	c_havok_child_shape_query query(input);
	query.set_shape((c_havok_ray_target_shape *)child);
	((c_havok_ray_target_shape *)child)->slot9(a, &query, c);
}
