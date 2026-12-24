// @flags /O2 /GL-
// Havok (third-party physics library): an object placing a child object by
// a transform, constructed from the child alone with the identity transform.
#include "child_transform.h"
#include <stddef.h>

// a point taken into the transform's frame: the position subtracted, then the
// transposed axes applied
static __forceinline __m128 havok_child_inverse_transform_point(s_havok_child_transform const &transform, __m128 const &point)
{
	__m128 offset = _mm_sub_ps(point, transform.columns[3]);
	__m128 c0 = transform.columns[0];
	__m128 c1 = transform.columns[1];
	__m128 c2 = transform.columns[2];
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

struct c_query_transform;

// a direction rotated by a transform's axes (0x2da6e0)
struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
};

// a segment cast against a shape: its two ends and two values passed along
struct s_havok_child_ray
{
	__m128 from;
	__m128 to;
	long filter_key;
	long filter;
};

// what a cast fills in, starting with the normal at the hit
struct s_havok_child_ray_hit : public s_havok_turned_direction
{
};

// a placement of a shape: two vectors, then its transform (0x2da450)
struct s_extent_transform
{
	__m128 rows[4];
	void compose(s_extent_transform const *a, s_extent_transform const *b);
};

struct s_havok_shape_placement
{
	__m128 previous_center;
	__m128 current_center;
	s_extent_transform transform;
};

// a shape (carried as its address) with its placement, its parent's value
// and its parent
struct s_havok_child_collidable
{
	unsigned long shape;
	long shape_key;
	s_havok_shape_placement const *placement;
	s_havok_child_collidable const *parent;
};

// the child seen through its vtable: slot 7 takes a direction in the child's
// own frame and gives back a distance along it
class c_havok_child_shape_queries
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual float slot_7(__m128 const *direction) { return 0.0f; }
	// casts a segment in the child's own frame
	virtual void slot_8(c_havok_child_ray_result *result, s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) {}
	// casts a segment in the child's own frame, results going to a collector
	virtual void slot_9(s_havok_child_ray const *ray, s_havok_child_collidable const *description, void *collector) {}
};

// @retail 0x2de890
c_child_transform::c_child_transform(c_havok_reference_counted *child_)
	: child(child_)
{
	transform.load_unit_columns();
	child->reference_count++;
}

// the direction taken into the child's frame (the transposed axes), the
// child's distance along it, and that point placed back by the transform and
// measured along the direction
// @retail 0x2de8e0
float c_child_transform::havok_transform_shape_get_reach(__m128 const &direction) const
{
	__m128 row0 = transform.columns[0];
	__m128 row1 = transform.columns[1];
	__m128 row2 = transform.columns[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const d = direction;
	__m128 local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, 0xaa)));
	__m128 const single = _mm_set_ss(((c_havok_child_shape_queries *)child)->slot_7(&local));
	__m128 const scaled = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), local);
	__m128 const point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(transform.columns[0], _mm_shuffle_ps(scaled, scaled, 0x00)),
		_mm_mul_ps(transform.columns[1], _mm_shuffle_ps(scaled, scaled, 0x55))),
		_mm_add_ps(_mm_mul_ps(transform.columns[2], _mm_shuffle_ps(scaled, scaled, 0xaa)), transform.columns[3]));
	__m128 const product = _mm_mul_ps(point, direction);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// a segment cast against the child: its ends taken into the child's frame,
// and the normal of a hit turned back by the transform
// @retail 0x2de9e0
c_havok_child_ray_result c_child_transform::havok_transform_shape_cast_ray(s_havok_child_ray const *ray, s_havok_child_ray_hit *hit) const
{
	s_havok_child_ray local;
	local.filter_key = ray->filter_key;
	local.filter = ray->filter;
	local.from = havok_child_inverse_transform_point(transform, ray->from);
	local.to = havok_child_inverse_transform_point(transform, ray->to);
	c_havok_child_ray_result result;
	((c_havok_child_shape_queries *)child)->slot_8(&result, &local, hit);
	if (result.value)
	{
		__m128 normal = hit->value;
		hit->rotate((c_query_transform const *)&transform, &normal);
	}
	return result;
}

// the same cast with results going to a collector: the child is described
// with its placement composed with the transform; the placement's transform is
// addressed from the placement's address, and the child's description takes
// its parent's value through the parent it was given
// @retail 0x2deb20
void c_child_transform::havok_transform_shape_collect_hits(s_havok_child_ray const *ray, s_havok_child_collidable const *description, void *collector) const
{
	s_havok_child_ray local;
	local.filter_key = ray->filter_key;
	local.from = havok_child_inverse_transform_point(transform, ray->from);
	local.filter = ray->filter;
	local.to = havok_child_inverse_transform_point(transform, ray->to);
	s_havok_shape_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose((s_extent_transform const *)((unsigned long)description->placement + offsetof(s_havok_shape_placement, transform)), (s_extent_transform const *)&transform);
	s_havok_child_collidable child_description;
	child_description.parent = description;
	child_description.placement = &placement;
	child_description.shape_key = child_description.parent->shape_key;
	child_description.shape = (unsigned long)child;
	((c_havok_child_shape_queries *)child)->slot_9(&local, &child_description, collector);
}
