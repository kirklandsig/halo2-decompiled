// @flags /O2 /GL-
// A ray cast against a sphere centered at the origin returns the entry fraction and outward normal.
// Tangencies, starts inside the sphere and hits at the far endpoint do not count.
// A hit overwrites the fraction regardless of its previous value.
#include "physlib_shuffle_orders.h"
#include "base_definitions.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_sphere_cast.h"
#include "physlib_dot_products.h"
#include "float_rounding.h"

#define k_physlib_ray_shift_radii_squared 100.0f

// Interpolation subtracts the fraction from one in all four lanes at once.
static __declspec(align(16)) const float g_physlib_vector_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// Returns true and writes the entry fraction and outward normal if the segment enters
// the sphere before its far endpoint. A miss leaves the hit record unchanged.
// When the closest point on the line is more than ten radii ahead, the quadratic uses that
// point as its origin to reduce rounding error. The hit fraction still refers to the original segment.
// @retail 0x2deda0
s_physlib_sphere_cast_answer c_physlib_sphere_cast_view::physlib_sphere_cast_segment(s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit) const
{
	float radius_squared = radius * radius;
	__m128 start = segment->start;
	__m128 end = segment->end;
	__m128 direction = _mm_sub_ps(end, start);
	float projection = physlib_vector_dot3(direction, start);
	float half_linear_coefficient = projection;
	// A segment that does not point toward the sphere's center cannot enter the sphere.
	if (projection >= 0.0f)
		return s_physlib_sphere_cast_answer(false);
	float length_squared = physlib_vector_dot3(direction, direction);
	__m128 origin;
	if (projection * projection > length_squared * radius_squared * k_physlib_ray_shift_radii_squared)
	{
		// With the closest point over ten radii away, a segment shorter than one radius cannot reach the sphere.
		if (length_squared < radius_squared)
			return s_physlib_sphere_cast_answer(false);
		projection = -projection;
		float fraction = projection / length_squared;
		__m128 scale = _mm_set_ps1(fraction);
		origin = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_vector_ones, scale), start), _mm_mul_ps(scale, end));
		half_linear_coefficient = 0.0f;
	}
	else
	{
		projection = 0.0f;
		origin = start;
	}

	// The fraction t from origin to the surface solves
	// length_squared * t * t + 2 * half_linear_coefficient * t + origin_squared - radius_squared = 0.
	// At the shifted origin half_linear_coefficient is zero, because the segment is perpendicular to the line
	// from the sphere's center. The smaller root gives entry. A double root only grazes the sphere.
	float origin_squared = physlib_vector_dot3(origin, origin);
	float discriminant = half_linear_coefficient * half_linear_coefficient - (origin_squared - radius_squared) * length_squared;
	if (discriminant <= 0.0f)
		return s_physlib_sphere_cast_answer(false);
	half_linear_coefficient = -half_linear_coefficient;
	float numerator = half_linear_coefficient - sqrt(discriminant);
	// Add back the shifted origin's segment fraction, scaled by length_squared (zero when unshifted).
	numerator += projection;
	if (numerator >= length_squared || numerator < 0.0f)
		return s_physlib_sphere_cast_answer(false);
	// The original stores numerator as a float before division, rounding it to float precision.
	float fraction = PORT_ROUNDED(numerator) / length_squared;
	hit->fraction = fraction;
	__m128 scale = _mm_set_ps1(fraction);
	__m128 point = _mm_add_ps(
		_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_vector_ones, scale), segment->start),
		_mm_mul_ps(scale, segment->end));
	// The original stores the point here before replacing it with the unit normal.
	hit->normal = point;
	float inverse_radius = 1.0f / radius;
	hit->part = NONE;
	__m128 inverse_scalar = _mm_set_ss(inverse_radius);
	__m128 inverse_scale = _mm_shuffle_ps(inverse_scalar, inverse_scalar, k_shuffle_splat_x);
	hit->normal = _mm_mul_ps(inverse_scale, point);
	return s_physlib_sphere_cast_answer(true);
}
