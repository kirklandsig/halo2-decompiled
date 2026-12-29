// @flags /O2 /GL-
// Two of the ray queries of a swept shape, which wraps a child and adds the motion of its body to some queries.
// The third, collect_hit, is in physlib_swept_shape.h.
// Rays test the child directly, without applying the sweep offset.
// cast_ray returns the result to the caller. collect_ray_hits sends hits to a collector callback.
// The ray, hit and collector arguments each hold an address in a long.

#include "physlib_swept_shape.h"

class c_physlib_ray_target_shape;

// The body record that the child's collect_hit receives. It holds the child shape with the key and
// placement of the parent body, and a link to that body.
class c_physlib_child_ray_body
{
public:
	c_physlib_ray_target_shape *shape;
	long key;
	long placement;
	const s_physlib_swept_ray_body *parent;

	__forceinline c_physlib_child_ray_body(const s_physlib_swept_ray_body *body)
	{
		parent = body;
		placement = body->key_placement.placement;
	}

	__forceinline void set_shape(c_physlib_ray_target_shape *value)
	{
		key = parent->key_placement.key;
		shape = value;
	}
};

// The child shape as the ray queries see it. They call only cast_ray and collect_hit. The slots before those
// two follow the virtual functions of c_physlib_swept_shape.
class c_physlib_ray_target_shape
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
	virtual s_physlib_swept_ray_result cast_ray(long ray, long hit) = 0;
	virtual void collect_hit(long ray, const c_physlib_child_ray_body *body, long collector) = 0;
};

// Returns the child's ray result unchanged, as four floats in this view.
// @retail 0x2dbe90
s_physlib_swept_ray_result c_physlib_swept_shape::cast_ray(long ray, long hit)
{
	return ((c_physlib_ray_target_shape *)child)->cast_ray(ray, hit);
}

// Passes the ray and hit collector to the child shape without applying the sweep offset.
// The child body inherits the parent's key and placement and links back to the parent.
// @retail 0x2dbeb0
void c_physlib_swept_shape::collect_ray_hits(long ray, const s_physlib_swept_ray_body *body, long collector)
{
	c_physlib_child_ray_body child_body(body);
	child_body.set_shape((c_physlib_ray_target_shape *)child);
	((c_physlib_ray_target_shape *)child)->collect_hit(ray, &child_body, collector);
}
