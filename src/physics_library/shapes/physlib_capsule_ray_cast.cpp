// @flags /O2 /GL- /GX
// The physics library casts a segment against a capsule. Start with physlib_capsule_cast_segment.
// Its two searches find the closest points of two infinite lines and the point on a segment
// closest to a given point.
// The capsule has a cylindrical side and a hemisphere at each end.
// k_shuffle_splat_x, k_shuffle_splat_y and k_shuffle_splat_z repeat the first, second and third
// components respectively in all four lanes.

#include "physlib_shuffle_orders.h"
#include "physlib_shape_type_names.h"
#include "physlib_tag_shape_queries.h"
#include "physlib_dot_products.h"
#include "physlib_segment_closest_points.h"
#include <math.h>
#include <xmmintrin.h>

// Largest finite float, used to initialize the line-pair squared distance before the query writes it.
#define k_maximum_float 3.40282347e+38f
// An axis with squared length at or below 2^-23 gets zero length and direction.
#define k_minimum_axis_length_squared 1.1920929e-07f

class c_physlib_line_pair_query
{
public:
	void physlib_lines_closest_points(__m128 const *first_point, __m128 const *first_direction, __m128 const *second_point, __m128 const *second_direction,
		float *distance_squared, float *first_fraction, float *second_fraction, __m128 *first_closest, __m128 *second_closest);
};

// Gives the fractions along each direction at which the lines are closest, those two points, and the square
// of the distance between them. Nearly parallel lines take the first line's own point, at fraction 0.
// @retail 0x2dddf0
void c_physlib_line_pair_query::physlib_lines_closest_points(__m128 const *first_point, __m128 const *first_direction, __m128 const *second_point, __m128 const *second_direction,
	float *distance_squared, float *first_fraction, float *second_fraction, __m128 *first_closest, __m128 *second_closest)
{
	__m128 const between = _mm_sub_ps(*second_point, *first_point);
	float const directions = physlib_vector_dot3(*first_direction, *second_direction);
	float const first_along = physlib_vector_dot3(*first_direction, between);
	float const second_along = physlib_vector_dot3(*second_direction, between);
	float const first_length_squared = physlib_vector_dot3(*first_direction, *first_direction);
	float const second_length_squared = physlib_vector_dot3(*second_direction, *second_direction);
	float const lengths = second_length_squared * first_length_squared;
	float const directions_squared = directions * directions;
	float const determinant = lengths - directions_squared;
	if (fabs(determinant) > (fabs(lengths) + directions_squared) * k_parallel_determinant_ratio)
	{
		*first_fraction = (second_length_squared * first_along - second_along * directions) / determinant;
	}
	else
	{
		*first_fraction = 0.0f;
	}
	float const second = (directions * *first_fraction - second_along) / second_length_squared;
	*second_fraction = second;
	__m128 const first_scale = _mm_set_ss(*first_fraction);
	__m128 const first_on_line = _mm_add_ps(*first_point,
		_mm_mul_ps(_mm_shuffle_ps(first_scale, first_scale, k_shuffle_splat_x), *first_direction));
	__m128 const second_scale = _mm_set_ss(second);
	__m128 const second_on_line = _mm_add_ps(*second_point,
		_mm_mul_ps(_mm_shuffle_ps(second_scale, second_scale, k_shuffle_splat_x), *second_direction));
	__m128 const offset = _mm_sub_ps(first_on_line, second_on_line);
	*first_closest = first_on_line;
	*second_closest = second_on_line;
	*distance_squared = physlib_vector_dot3(offset, offset);
}


class c_physlib_segment_point_query
{
public:
	void physlib_segment_closest_point(__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out);
};

// Writes the point on the segment closest to the given point.
// A projection before start gives start. A projection past end gives end. Otherwise out gets the projection.
// @retail 0x2ddfc0
void c_physlib_segment_point_query::physlib_segment_closest_point(__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out)
{
	__m128 const segment_start = start;
	__m128 const segment_end = end;
	__m128 const direction = _mm_sub_ps(segment_end, segment_start);
	__m128 const product = _mm_mul_ps(direction, _mm_sub_ps(segment_start, point));
	float along;
	_mm_store_ss(&along, _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product)));
	float length_squared;
	physlib_vector_store_dot3(&length_squared, direction, direction);
	if ((along = -along) <= 0.0f)
	{
		out = segment_start;
	}
	else if (along >= length_squared)
	{
		out = segment_end;
	}
	else
	{
		__m128 const single = _mm_set_ss(along / length_squared);
		out = _mm_add_ps(segment_start, _mm_mul_ps(_mm_shuffle_ps(single, single, k_shuffle_splat_x), direction));
	}
}

#include "counted_reference_objects.h"
#include "physlib_simd_scalar.h"

static __declspec(align(16)) const float g_physlib_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// The ray meets each end cap as a sphere. This view of c_physlib_sphere_shape in physlib_sphere_shape.cpp has only the
// user value, the radius after it and the constructor to match the original's code. The define gives the view the
// real class name, because the constructor it calls is the one defined in that file.
#define c_physlib_end_cap_sphere_view c_physlib_sphere_shape
class c_physlib_end_cap_sphere_view : public c_reference_object
{
public:
	c_physlib_end_cap_sphere_view(real sphere_radius);

	long user_value;
	float radius;
};
#undef c_physlib_end_cap_sphere_view

#include "physlib_sphere_cast.h"

// A segment cast at an end cap. The sphere's cast reads only start and end, the two fields of s_physlib_segment.
// The two words after them are the filter fields of s_physlib_collection_ray_input. Nothing here reads them.
struct s_physlib_capsule_cap_ray
{
	__m128 start;
	__m128 end;
	long collision_filter; // Not set for an end cap.
	long filter;
};

// The first lane of the result holds the sum of the squares of x, y and z.
__forceinline __m128 physlib_capsule_ray_length_squared(__m128 const &value)
{
	__m128 const product = _mm_mul_ps(value, value);
	return _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z), _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product));
}

// one over the square root of the first term, an estimate refined by one Newton step
__forceinline __m128 physlib_capsule_normal_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const half = _mm_set_ss(0.5f);
	__m128 const three = _mm_set_ss(3.0f);
	return _mm_mul_ss(_mm_mul_ss(half, estimate), _mm_sub_ss(three, _mm_mul_ss(_mm_mul_ss(value, estimate), estimate)));
}

// One over the square root of the first term, as physlib_capsule_normal_inverse_sqrt gives it. The constants are
// loaded before the estimate to match the original's code.
__forceinline __m128 physlib_capsule_direction_inverse_sqrt(__m128 const &value)
{
	__m128 const half = _mm_set_ss(0.5f);
	__m128 const three = _mm_set_ss(3.0f);
	__m128 const estimate = _mm_rsqrt_ss(value);
	return _mm_mul_ss(_mm_mul_ss(half, estimate), _mm_sub_ss(three, _mm_mul_ss(_mm_mul_ss(value, estimate), estimate)));
}

// Gives the point at the supplied fraction of the way from start to end.
__forceinline __m128 physlib_capsule_interpolate_point(__m128 const &start, __m128 const &end, float fraction)
{
	__m128 const scale = _mm_set_ps1(fraction);
	__m128 first = _mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, scale);
	first = _mm_mul_ps(first, start);
	__m128 const second = _mm_mul_ps(scale, end);
	return _mm_add_ps(first, second);
}

// Returns whether the segment hits the capsule and writes the fraction and outward normal on a hit.
// A start inside the capsule misses. Entry into the infinite cylinder selects the side or an end cap.
// The side accepts fraction 1 and tangencies. The sphere test for a cap excludes both.
// @retail 0x2de1b0
s_physlib_sphere_cast_answer c_physlib_capsule_cast_view::physlib_capsule_cast_segment(s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit)
{
	// Reject segments that start inside the capsule.
	__m128 start;
	{
		__m128 closest;
		((c_physlib_segment_point_query *)this)->physlib_segment_closest_point(segment->start, vertices[0], vertices[1], closest);
		start = segment->start;
		float distance;
		_mm_store_ss(&distance, _mm_sqrt_ss(physlib_capsule_ray_length_squared(_mm_sub_ps(start, closest))));
		if (distance < radius)
		{
			return s_physlib_sphere_cast_answer(false);
		}
	}

	// Find the closest points between the ray line and the capsule axis line.
	float distance_squared = k_maximum_float;
	__m128 end = segment->end;
	__m128 ray = _mm_sub_ps(end, start);
	__m128 const capsule_start = vertices[0];
	__m128 const capsule_end = vertices[1];
	__m128 axis = _mm_sub_ps(capsule_end, capsule_start);
	float ray_fraction;
	{
		float axis_fraction;
		__m128 ray_closest;
		__m128 axis_closest;
		((c_physlib_line_pair_query *)this)->physlib_lines_closest_points(&segment->start, &ray, &vertices[0], &axis,
			&distance_squared, &ray_fraction, &axis_fraction, &ray_closest, &axis_closest);
	}
	if (distance_squared > radius * radius)
	{
		return s_physlib_sphere_cast_answer(false);
	}

	// Compute the unit axis direction and length.
	float axis_length;
	__m128 axis_direction;
	float axis_length_squared = physlib_vector_dot3(axis, axis);
	if (axis_length_squared > k_minimum_axis_length_squared)
	{
		__m128 const sum = physlib_capsule_ray_length_squared(axis);
		__m128 scale = physlib_capsule_direction_inverse_sqrt(sum);
		scale = _mm_shuffle_ps(scale, scale, k_shuffle_splat_x);
		axis_direction = _mm_mul_ps(scale, axis);
		float length;
		_mm_store_ss(&length, _mm_mul_ss(sum, scale));
		axis_length = length;
	}
	else
	{
		axis_length = 0.0f;
		axis_direction = _mm_setzero_ps();
	}

	// Step back from the closest point to where the ray enters the endless cylinder. Only the part of the ray
	// at right angles to the axis counts for that.
	float const along = -physlib_vector_dot3(ray, axis_direction);
	ray = _mm_add_ps(ray, _mm_mul_ps(_mm_set_ps1(along), axis_direction));
	float inverse_length;
	_mm_store_ss(&inverse_length, physlib_capsule_direction_inverse_sqrt(physlib_capsule_ray_length_squared(ray)));
	float const back_fraction = (float)sqrt(radius * radius - distance_squared) * inverse_length;
	ray_fraction = ray_fraction - back_fraction;
	if (ray_fraction > 1.0f)
	{
		return s_physlib_sphere_cast_answer(false);
	}

	// Test whether cylinder entry lies on the side between the two end caps.
	float const capsule_start_along = physlib_vector_dot3(capsule_start, axis_direction);
	__m128 const entry = physlib_capsule_interpolate_point(start, end, ray_fraction);
	float const entry_along = physlib_vector_dot3(entry, axis_direction) - capsule_start_along;
	if (ray_fraction >= 0.0f && entry_along > 0.0f && entry_along < axis_length)
	{
		// The side is hit: the normal points from the axis to the entry point.
		s_physlib_simd_scalar const fraction(entry_along / axis_length);
		__m128 const scale = _mm_shuffle_ps(fraction.scalar, fraction.scalar, k_shuffle_splat_x);
		__m128 const second = _mm_mul_ps(scale, capsule_end);
		__m128 const first = _mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, scale),
			capsule_start);
		__m128 const on_axis = _mm_add_ps(first, second);
		__m128 const outward = _mm_sub_ps(entry, on_axis);
		__m128 const inverse = physlib_capsule_normal_inverse_sqrt(physlib_capsule_ray_length_squared(outward));
		hit->normal = _mm_mul_ps(_mm_shuffle_ps(inverse, inverse, k_shuffle_splat_x), outward);
		hit->fraction = ray_fraction;
		hit->part = NONE;
		return s_physlib_sphere_cast_answer(true);
	}

	// No end cap is hit when the start lies outside the endless cylinder and the entry is behind the start.
	float const start_along = physlib_vector_dot3(start, axis_direction) - capsule_start_along;
	__m128 const start_on_axis = physlib_capsule_interpolate_point(capsule_start, capsule_end,
		start_along / axis_length);
	float start_distance;
	_mm_store_ss(&start_distance, _mm_sqrt_ss(physlib_capsule_ray_length_squared(_mm_sub_ps(start, start_on_axis))));
	if (start_distance > radius && ray_fraction < 0.0f)
	{
		return s_physlib_sphere_cast_answer(false);
	}
	// The sphere's cast takes a sphere at the origin, so the segment is shifted to bring the end cap's center there.
	s_physlib_capsule_cap_ray cap;
	cap.filter = 0;
	if (entry_along <= 0.0f)
	{
		start = _mm_sub_ps(start, capsule_start);
		end = _mm_sub_ps(end, capsule_start);
	}
	else
	{
		start = _mm_sub_ps(start, capsule_end);
		end = _mm_sub_ps(end, capsule_end);
	}
	cap.start = start;
	cap.end = end;
	{
		c_physlib_sphere_shape sphere(radius);
		return ((c_physlib_sphere_cast_view const *)&sphere)->physlib_sphere_cast_segment((s_physlib_segment const *)&cap, hit);
	}
}
