// @flags /O2 /GL-
// Ray casts against a multisphere record the sphere index, segment fraction and surface normal
// at the nearest entry into a sphere.

#include <math.h>
#include "sphere_set_shape.h"

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

inline float havok_multisphere_ray_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

struct s_havok_multisphere_segment
{
	__m128 start;
	__m128 end;
};

// The part is the sphere index. The fraction measures progress from the start of the segment.
struct s_havok_multisphere_ray_hit
{
	__m128 normal;
	long part;
	float fraction;
};

struct s_havok_multisphere_element
{
	float centre[3];
	float radius;
};

class c_havok_multisphere_ray_query
{
public:
	char unknown0[0xc];
	int sphere_count;
	s_havok_multisphere_element spheres[1];

	s_havok_sphere_set_hit havok_multisphere_cast_ray(s_havok_multisphere_segment const *segment, s_havok_multisphere_ray_hit *hit) const;
};

// Only an entry before the current hit and before the segment end counts. Tangencies and exits
// from inside a sphere are ignored. A hidden pointer carries the one-byte result back to the caller.
// @retail 0x2fc670
s_havok_sphere_set_hit c_havok_multisphere_ray_query::havok_multisphere_cast_ray(s_havok_multisphere_segment const *segment, s_havok_multisphere_ray_hit *hit) const
{
	bool found = false;
	for (int i = 0; i < sphere_count; i++)
	{
		// Put the sphere centre at the origin for the segment intersection.
		__m128 const centre = *(__m128 const *)&spheres[i];
		__m128 const end = _mm_sub_ps(segment->end, centre);
		__m128 const start = _mm_sub_ps(segment->start, centre);
		__m128 const direction = _mm_sub_ps(end, start);
		float const start_distance_squared = havok_multisphere_ray_dot3(start, start);
		float const linear_term = havok_multisphere_ray_dot3(direction, start) * 2.0f;
		// Skip segments that do not start moving towards the centre (any entry root is negative).
		if (linear_term >= 0.0f)
		{
			continue;
		}
		float const length_squared = havok_multisphere_ray_dot3(direction, direction);
		float const discriminant = linear_term * linear_term
			- (start_distance_squared - spheres[i].radius * spheres[i].radius) * length_squared * 4.0f;
		if (discriminant <= 0.0f)
		{
			continue;
		}
		// The smaller root is still scaled by the squared segment length.
		// Test both endpoints before dividing to get the fraction.
		float const scaled_entry = (-linear_term - sqrtf(discriminant)) * 0.5f;
		if (scaled_entry >= length_squared)
		{
			continue;
		}
		if (scaled_entry < 0.0f)
		{
			continue;
		}
		float const fraction = scaled_entry / length_squared;
		if (fraction < hit->fraction)
		{
			hit->fraction = fraction;
			found = true;
			__m128 const scale = _mm_set_ps1(fraction);
			__m128 const point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, scale), start),
				_mm_mul_ps(scale, end));
			hit->normal = point;
			__m128 const inverse_radius = _mm_set_ss(1.0f / spheres[i].radius);
			hit->part = i;
			hit->normal = _mm_mul_ps(_mm_shuffle_ps(inverse_radius, inverse_radius, 0), point);
		}
	}
	return s_havok_sphere_set_hit(found);
}

// The caller supplies a full hit record starting at out, with its fraction set to the cutoff.
s_havok_sphere_set_hit c_sphere_set_shape::cast_ray(void const *query, __m128 *out) const
{
	return ((c_havok_multisphere_ray_query const *)this)->havok_multisphere_cast_ray(
		(s_havok_multisphere_segment const *)query, (s_havok_multisphere_ray_hit *)out);
}
