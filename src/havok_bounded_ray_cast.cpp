// @flags /O2 /GL-
// Casting a ray against every body in the list of a box-shaped query volume. The game reaches it through
// havok_bounded_ray_find_nearest, which keeps the ray inside the box. Havok is a third-party physics library.
#include <xmmintrin.h>

class c_query_callback;

// three axes and a position
struct s_havok_ray_body_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_ray_body_motion
{
	char unknown0[0x20];
	s_havok_ray_body_transform transform;
};

struct s_havok_bounded_ray_body;

// The shape receives both endpoints in its own frame. A collection uses filter_data to decide
// which children to test, with collision_filter as the ray's filter key.
struct s_havok_shape_local_ray
{
	s_havok_shape_local_ray() : filter_data(0) {}

	__m128 from;
	__m128 to;
	long collision_filter;
	void const *filter_data;
};

class c_havok_bounded_ray_target
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	// casts a ray against the shape and reports the hits to the callback
	virtual void cast_ray(s_havok_shape_local_ray const *ray, s_havok_bounded_ray_body const *body, c_query_callback *callback) const {}
};

struct s_havok_bounded_ray_body
{
	c_havok_bounded_ray_target const *shape;
	long key;
	s_havok_ray_body_motion const *motion;
};

// The flag requests the world's filter for collection children. havok_bounded_ray_find_nearest
// clears it and leaves collision_filter unset. The cast still copies that word into the local ray.
struct s_bounded_ray
{
	__m128 from;
	__m128 to;
	bool flag;
	long collision_filter;
};

// the physics world, for its collision filter
struct s_havok_ray_filter_owner
{
	char unknown0[0xd0];
	char *filter;
};

// a box-shaped query volume with its list of bodies
class c_havok_bounds_volume_ray_query
{
public:
	char unknown0[8];
	s_havok_ray_filter_owner *filter_owner;
	char unknown0c[0x74];
	s_havok_bounded_ray_body **bodies;
	long body_count;

	void cast_ray(s_bounded_ray const *ray, c_query_callback *callback);
};

// Takes a point into the transform's frame: subtracts the position, then applies the transposed axes.
static __forceinline __m128 havok_ray_endpoint_to_local(s_havok_ray_body_transform const &transform, __m128 const &point)
{
	__m128 c0 = transform.axes[0];
	__m128 c1 = transform.axes[1];
	__m128 c2 = transform.axes[2];
	__m128 offset = _mm_sub_ps(point, transform.position);
	__m128 t0 = _mm_shuffle_ps(c0, c1, 0x44);
	__m128 t2 = _mm_shuffle_ps(c0, c1, 0xee);
	__m128 t1 = _mm_shuffle_ps(c2, c2, 0x44);
	__m128 t3 = _mm_shuffle_ps(c2, c2, 0xee);
	__m128 row_0 = _mm_shuffle_ps(t0, t1, 0x88);
	__m128 row_1 = _mm_shuffle_ps(t0, t1, 0xdd);
	__m128 row_2 = _mm_shuffle_ps(t2, t3, 0x88);
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(offset, offset, 0x00)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(offset, offset, 0x55))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(offset, offset, 0xaa)));
}

// Each shape gets the ray in its own body's frame. A body without a shape is skipped.
// @retail 0x30b130
void c_havok_bounds_volume_ray_query::cast_ray(s_bounded_ray const *ray, c_query_callback *callback)
{
	s_havok_shape_local_ray local;
	local.collision_filter = ray->collision_filter;
	if (ray->flag && filter_owner->filter != 0)
	{
		// The world's collision filter has its ray-versus-child interface at offset 0x10.
		local.filter_data = filter_owner->filter + 0x10;
	}
	else
	{
		local.filter_data = 0;
	}
	s_havok_bounded_ray_body **body = bodies;
	for (int remaining_after_current = body_count - 1; remaining_after_current >= 0; remaining_after_current--, body++)
	{
		c_havok_bounded_ray_target const *shape = (*body)->shape;
		if (shape != 0)
		{
			s_havok_ray_body_transform const &transform = (*body)->motion->transform;
			local.from = havok_ray_endpoint_to_local(transform, ray->from);
			local.to = havok_ray_endpoint_to_local(transform, ray->to);
			shape->cast_ray(&local, *body, callback);
		}
	}
}
