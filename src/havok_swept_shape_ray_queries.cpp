// @flags /O2 /GL-
// Ray casts test the child shape directly, without applying the sweep offset.

#include "havok_swept_shape.h"

class c_havok_ray_target_shape;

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
		placement = body->range.placement;
	}

	__forceinline void set_shape(c_havok_ray_target_shape *value)
	{
		key = parent->range.key;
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
s_havok_swept_ray_result c_havok_swept_shape::cast_ray(long ray, long hit)
{
	return ((c_havok_ray_target_shape *)child)->slot8(ray, hit);
}

// Slot 16 calls the child's hit collector interface in slot 9. The child body inherits
// the parent's key and placement and links back to the parent.
// @retail 0x2dbeb0
void c_havok_swept_shape::slot_16(long ray, const s_havok_swept_ray_body *parent_body, long collector)
{
	c_havok_child_shape_query query(parent_body);
	query.set_shape((c_havok_ray_target_shape *)child);
	((c_havok_ray_target_shape *)child)->slot9(ray, &query, collector);
}
