// @flags /O2 /GL-
// Casting a ray against every body in the list of a box-shaped query volume. The game reaches it through
// physlib_bounded_ray_find_nearest, which keeps the ray inside the box.
#include <xmmintrin.h>
#include "physlib_bounded_ray.h"
#include "physlib_query_transform.h"

// The world's collision filter has several interfaces. The one that decides about a ray and a child shape starts at
// this offset in bytes.
#define k_physlib_filter_ray_interface_offset 0x10

class c_query_callback;

struct s_physlib_bounded_ray_body;

// The endpoints are in the shape's frame. collision_filter is the ray's filter key.
// Collections read this as s_physlib_collection_ray_input. The optional filter decides which children
// to test. A null filter lets the ray test every child.
struct s_physlib_shape_local_ray
{
	s_physlib_shape_local_ray() : filter(0) {}

	__m128 from;
	__m128 to;
	long collision_filter;
	void const *filter;
};

// collect_hit reports hits to a callback. single_hit_cast tests for one hit. The earlier entries only hold their places here,
// so their signatures are omitted. c_shape_query_base declares the full interface.
class c_physlib_bounded_ray_target
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void shape_kind() {}
	virtual void get_bounds() {}
	virtual void reach() {}
	virtual void single_hit_cast() {}
	// Reports ray hits on this shape to the callback.
	virtual void collect_hit(s_physlib_shape_local_ray const *ray, s_physlib_bounded_ray_body const *body, c_query_callback *callback) const {}
};

// The part of a body in the volume's list that the cast reads: its shape, the shape's key and where the body is.
struct s_physlib_bounded_ray_body
{
	c_physlib_bounded_ray_target const *shape;
	long key;
	s_physlib_query_placement const *placement;
};

// the physics world, for its collision filter
struct s_physlib_ray_filter_owner
{
	char unknown0[0xd0];
	char *filter;
};

// Takes a point into the transform's frame: subtracts the position, then applies the transposed axes. The first
// shuffles turn the three axes from columns into rows.
static __forceinline __m128 physlib_ray_endpoint_to_local(c_query_transform const &transform, __m128 const &point)
{
	__m128 c0 = transform.axes[0];
	__m128 c1 = transform.axes[1];
	__m128 c2 = transform.axes[2];
	__m128 offset = _mm_sub_ps(point, transform.position);
	__m128 t0 = _mm_shuffle_ps(c0, c1, _MM_SHUFFLE(1, 0, 1, 0));
	__m128 t2 = _mm_shuffle_ps(c0, c1, _MM_SHUFFLE(3, 2, 3, 2));
	__m128 t1 = _mm_shuffle_ps(c2, c2, _MM_SHUFFLE(1, 0, 1, 0));
	__m128 t3 = _mm_shuffle_ps(c2, c2, _MM_SHUFFLE(3, 2, 3, 2));
	__m128 row_0 = _mm_shuffle_ps(t0, t1, _MM_SHUFFLE(2, 0, 2, 0));
	__m128 row_1 = _mm_shuffle_ps(t0, t1, _MM_SHUFFLE(3, 1, 3, 1));
	__m128 row_2 = _mm_shuffle_ps(t2, t3, _MM_SHUFFLE(2, 0, 2, 0));
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(offset, offset, _MM_SHUFFLE(0, 0, 0, 0))),
		_mm_mul_ps(row_1, _mm_shuffle_ps(offset, offset, _MM_SHUFFLE(1, 1, 1, 1)))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(offset, offset, _MM_SHUFFLE(2, 2, 2, 2))));
}

// Casts the ray against the shape of every body in the volume's list. The callback receives the hits.
// Each shape gets the ray in its own body's frame. A body without a shape is skipped.
// @retail 0x30b130
void c_physlib_bounds_volume_ray_query::cast_ray(s_bounded_ray const *ray, c_query_callback *callback)
{
	s_physlib_shape_local_ray local;
	local.collision_filter = ray->collision_filter;
	if (ray->filter_children && filter_owner->filter != 0)
	{
		local.filter = filter_owner->filter + k_physlib_filter_ray_interface_offset;
	}
	else
	{
		local.filter = 0;
	}
	s_physlib_bounded_ray_body **body = bodies;
	for (int remaining_after_current = body_count - 1; remaining_after_current >= 0; remaining_after_current--, body++)
	{
		c_physlib_bounded_ray_target const *shape = (*body)->shape;
		if (shape != 0)
		{
			c_query_transform const &transform = (*body)->placement->transform;
			local.from = physlib_ray_endpoint_to_local(transform, ray->from);
			local.to = physlib_ray_endpoint_to_local(transform, ray->to);
			shape->collect_hit(&local, *body, callback);
		}
	}
}
