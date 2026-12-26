// @flags /O2 /GL-
// A ray cast against a sphere centred at the origin returns the entry fraction and outward normal.
// Tangencies, starts inside the sphere and hits at the far endpoint do not count.
// A hit overwrites the fraction regardless of its previous value.
#include <math.h>
#include <xmmintrin.h>
#include "havok_sphere_cast.h"
#if GAME_BUILD
#include "float_rounding.h"
#endif

static __declspec(align(16)) const float g_havok_vector_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

inline float havok_sphere_ray_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// When the closest point on the line is more than ten radii ahead, the quadratic uses that
// point as its origin to reduce rounding error. The hit fraction still refers to the original segment.
// @retail 0x2deda0
s_havok_sphere_cast_answer c_havok_sphere_cast_view::havok_sphere_cast_segment(s_havok_segment const *segment, s_havok_sphere_ray_hit *hit) const
{
	float radius_squared = radius * radius;
	__m128 start = segment->start;
	__m128 end = segment->end;
	__m128 direction = _mm_sub_ps(end, start);
	float projection = havok_sphere_ray_dot3(direction, start);
	float coefficient = projection;
	if (projection >= 0.0f)
		return s_havok_sphere_cast_answer(false);
	float length_squared = havok_sphere_ray_dot3(direction, direction);
	__m128 origin;
	if (projection * projection > length_squared * radius_squared * 100.0f)
	{
		// With the closest point over ten radii away, a segment shorter than one radius cannot reach the sphere.
		if (length_squared < radius_squared)
			return s_havok_sphere_cast_answer(false);
		projection = -projection;
		float fraction = projection / length_squared;
		__m128 scale = _mm_set_ps1(fraction);
		origin = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_vector_ones, scale), start), _mm_mul_ps(scale, end));
		coefficient = 0.0f;
	}
	else
	{
		projection = 0.0f;
		origin = start;
	}
	float origin_squared = havok_sphere_ray_dot3(origin, origin);
	float discriminant = coefficient * coefficient - (origin_squared - radius_squared) * length_squared;
	if (discriminant <= 0.0f)
		return s_havok_sphere_cast_answer(false);
	coefficient = -coefficient;
	float numerator = coefficient - sqrt(discriminant);
	// Add back the shifted origin's segment fraction, scaled by length_squared (zero when unshifted).
	numerator += projection;
	if (numerator >= length_squared || numerator < 0.0f)
		return s_havok_sphere_cast_answer(false);
#if GAME_BUILD
	/* The original has stored numerator by now, and so rounded it. */
	float fraction = PORT_ROUNDED(numerator) / length_squared;
#else
	float fraction = numerator / length_squared;
#endif
	hit->fraction = fraction;
	__m128 scale = _mm_set_ps1(fraction);
	__m128 point = _mm_add_ps(
		_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_vector_ones, scale), segment->start),
		_mm_mul_ps(scale, segment->end));
	hit->normal = point;
	float inverse_radius = 1.0f / radius;
	hit->part = -1;
	__m128 inverse_scalar = _mm_set_ss(inverse_radius);
	__m128 inverse_scale = _mm_shuffle_ps(inverse_scalar, inverse_scalar, 0);
	hit->normal = _mm_mul_ps(inverse_scale, point);
	return s_havok_sphere_cast_answer(true);
}
