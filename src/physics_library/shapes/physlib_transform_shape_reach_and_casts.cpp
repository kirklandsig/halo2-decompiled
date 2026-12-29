// @flags /O2 /GL-
// c_child_transform is the shape. s_physlib_child_transform holds its child's rotation and translation.
// The shape converts directions and ray endpoints to the child's frame before querying the child.
// Reach is the distance the shape extends along a given direction.
// The constructor retains the child and starts it at the parent's origin with their axes aligned.
// physlib_transform_shape_cast_ray reports whether the ray hit. physlib_transform_shape_collect_hits passes hits
// to a collector, which needs the child's placement in the world.

#include "physlib_query_transform.h"
#include "child_transform.h"
#include "physlib_shape_extents.h"
#include "physlib_matrix_compare.h"
#include "physlib_convex_pair.h"
#include <stddef.h>

// Returns the point in child coordinates. It subtracts the child's position and applies the inverse rotation.
static __forceinline __m128 physlib_child_inverse_transform_point(s_physlib_child_transform const &transform, __m128 const &point)
{
	__m128 offset = _mm_sub_ps(point, transform.columns[_child_transform_position]);
	__m128 c0 = transform.columns[_child_transform_forward];
	__m128 c1 = transform.columns[_child_transform_left];
	__m128 c2 = transform.columns[_child_transform_up];
	// Transposing the rotation turns its columns into the axes of the inverse.
	// Even and odd lanes separate the paired coordinates into rows.
	__m128 t0 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_xy_pair);
	__m128 t2 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_zw_pair);
	__m128 t1 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_xy_pair);
	__m128 t3 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_zw_pair);
	__m128 row_0 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_even_lanes);
	__m128 row_1 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_odd_lanes);
	__m128 row_2 = _mm_shuffle_ps(t2, t3, k_pair_shuffle_even_lanes);
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(offset, offset, k_physlib_splat_x)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(offset, offset, k_physlib_splat_y))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(offset, offset, k_physlib_splat_z)));
}

// filter_key is the ray's collision filter key. filter holds the address of a filter that selects
// which children of a collection to test, or zero for all children. Both pass unchanged to the child.
struct s_physlib_child_ray
{
	__m128 from;
	__m128 to;
	long filter_key;
	long filter;
};

// This view exposes only the normal at the start of the hit record.
// The caller must supply the full record with space for the normal, key and fraction.
// The fraction must be initialized before the cast.
struct s_physlib_child_ray_hit : public s_physlib_turned_direction
{
};

// A body's place in the world: its previous and current center of mass and the transform of its shape.
struct s_physlib_shape_placement
{
	__m128 previous_center;
	__m128 current_center;
	s_extent_transform transform;
};

// The body whose shape a ray tests. The body made for the child links back to the body of the transform shape.
struct s_physlib_child_collidable
{
	unsigned long shape; // Address of the shape.
	long shape_key;
	s_physlib_shape_placement const *placement;
	s_physlib_child_collidable const *parent;
};

// Only reach, cast_ray and collect_ray_hits are called through this view of the child.
// reach returns the distance the child reaches along a direction in its own frame.
class c_physlib_child_shape_queries
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void shape_kind() {}
	virtual void get_bounds() {}
	virtual float reach(__m128 const *direction) { return 0.0f; }
	// Writes a single hit.
	virtual void cast_ray(c_physlib_child_ray_result *result, s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) {}
	// Sends hits to a collector.
	virtual void collect_ray_hits(s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) {}
};

// Retains the child and sets its placement to the identity transform.
// This constructor takes no placement from the caller.
// @retail 0x2de890
c_child_transform::c_child_transform(c_physlib_reference_counted *child_shape)
	: child(child_shape)
{
	transform.load_unit_columns();
	child->reference_count++;
}

// Returns how far the shape extends along a unit direction in the parent's frame.
// The child's reach scales the inverse-rotated direction to give a point in child coordinates.
// The function transforms that point back and projects it onto the original direction.
// This includes the child's offset.
// @retail 0x2de8e0
float c_child_transform::physlib_transform_shape_get_reach(__m128 const &direction) const
{
	__m128 row0 = transform.columns[_child_transform_forward];
	__m128 row1 = transform.columns[_child_transform_left];
	__m128 row2 = transform.columns[_child_transform_up];
	__m128 row3 = row2; // The transpose takes four rows. Only the first three results are used.
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const d = direction;
	__m128 local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, k_physlib_splat_z)));
	__m128 const child_reach = _mm_set_ss(((c_physlib_child_shape_queries *)child)->reach(&local));
	__m128 const scaled = _mm_mul_ps(_mm_shuffle_ps(child_reach, child_reach, k_physlib_splat_x), local);
	__m128 const point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(transform.columns[_child_transform_forward], _mm_shuffle_ps(scaled, scaled, k_physlib_splat_x)),
		_mm_mul_ps(transform.columns[_child_transform_left], _mm_shuffle_ps(scaled, scaled, k_physlib_splat_y))),
		_mm_add_ps(_mm_mul_ps(transform.columns[_child_transform_up],
		_mm_shuffle_ps(scaled, scaled, k_physlib_splat_z)), transform.columns[_child_transform_position]));
	__m128 const product = _mm_mul_ps(point, direction);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	return result;
}

// Casts the ray in child coordinates and returns a nonzero value on a hit.
// On a hit, it rotates the normal back to the caller's frame.
// @retail 0x2de9e0
c_physlib_child_ray_result c_child_transform::physlib_transform_shape_cast_ray(s_physlib_child_ray const *ray, s_physlib_child_ray_hit *hit) const
{
	s_physlib_child_ray local;
	local.filter_key = ray->filter_key;
	local.filter = ray->filter;
	local.from = physlib_child_inverse_transform_point(transform, ray->from);
	local.to = physlib_child_inverse_transform_point(transform, ray->to);
	c_physlib_child_ray_result result;
	((c_physlib_child_shape_queries *)child)->cast_ray(&result, &local, hit);
	if (result.value)
	{
		__m128 normal = hit->value;
		// Both transform views start with the same three rotation columns.
		hit->rotate((c_query_transform const *)&transform, &normal);
	}
	return result;
}

// Reports ray hits through the child shape.
// The collector sees the child with its combined placement and its parent's shape key.
// The ray endpoints are in child coordinates.
// @retail 0x2deb20
void c_child_transform::physlib_transform_shape_collect_hits(s_physlib_child_ray const *ray, s_physlib_child_collidable const *body, void *collector) const
{
	s_physlib_child_ray local;
	local.filter_key = ray->filter_key;
	local.from = physlib_child_inverse_transform_point(transform, ray->from);
	local.filter = ray->filter;
	local.to = physlib_child_inverse_transform_point(transform, ray->to);
	s_physlib_shape_placement placement;
	placement.previous_center = body->placement->previous_center;
	placement.current_center = body->placement->current_center;
	// The first argument is &body->placement->transform.
	// The explicit offset is written this way to match the original's code.
	placement.transform.compose(
		(s_extent_transform const *)((unsigned long)body->placement + offsetof(s_physlib_shape_placement, transform)),
		(s_extent_transform const *)&transform);
	s_physlib_child_collidable child_body;
	child_body.parent = body;
	child_body.placement = &placement;
	child_body.shape_key = child_body.parent->shape_key;
	child_body.shape = (unsigned long)child;
	((c_physlib_child_shape_queries *)child)->collect_ray_hits(&local, &child_body, collector);
}
