// @flags /O2 /GL-
// Havok (third-party physics library): the bounding box of a transformed capsule, a line segment with a radius.
#include "physics_part_tables.h"
#include "havok_shuffle_orders.h"

struct s_havok_shape_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_bounds_corner
{
	__m128 value;

	void set_max(__m128 const &a, __m128 const &b) { value = _mm_max_ps(a, b); }
	void set_min(__m128 const &a, __m128 const &b) { value = _mm_min_ps(a, b); }
	void add(__m128 const &a) { value = _mm_add_ps(value, a); }
	void subtract(__m128 const &a) { value = _mm_sub_ps(value, a); }
};

struct s_havok_shape_bounds
{
	s_havok_bounds_corner lower;
	s_havok_bounds_corner upper;
};

// Transforms both endpoints and expands their box by the radius plus tolerance on each axis. The lower corner is
// finished before the upper one is started to match the original's code.
// @retail 0x2de0f0
void c_physics_capsule_shape::get_bounds(s_havok_shape_transform const &transform, float tolerance, s_havok_shape_bounds &out) const
{
	__m128 const grow = _mm_set1_ps(tolerance + radius);
	__m128 points[k_capsule_endpoint_count];
	__m128 const *end = ends;
	__m128 *point = points;
	for (int i = k_capsule_endpoint_count - 1; i >= 0; i--)
	{
		__m128 const p = *end;
		*point = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(transform.axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x)),
			_mm_mul_ps(transform.axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y))),
			_mm_add_ps(_mm_mul_ps(transform.axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), transform.position));
		end++;
		point++;
	}
	out.lower.set_min(points[0], points[1]);
	out.lower.subtract(grow);
	out.upper.set_max(points[0], points[1]);
	out.upper.add(grow);
}
