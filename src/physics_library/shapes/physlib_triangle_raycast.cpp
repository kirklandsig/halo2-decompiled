// @flags /O2 /GL-
// A ray can hit either side of a triangle. The test uses the plane and edges through the three
// corners and ignores the triangle's collision radius.
#include "triangle_shape.h"
#include "physlib_matrix_compare.h"
#include "physlib_shuffle_orders.h"
#include "physlib_dot_products.h"

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4];
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

#define k_physlib_triangle_ray_minimum_weight -0.0001f

struct s_physlib_convex_ray_input
{
	__m128 from;
	__m128 to;
};

// The cross product of the first three components.
__forceinline __m128 physlib_triangle_raycast_cross3(__m128 const &a, __m128 const &b)
{
	__m128 const b_yzx = _mm_shuffle_ps(b, b, k_shuffle_yzx);
	__m128 const b_zxy = _mm_shuffle_ps(b, b, k_shuffle_zxy);
	__m128 const a_zxy = _mm_shuffle_ps(a, a, k_shuffle_zxy);
	__m128 const a_yzx = _mm_shuffle_ps(a, a, k_shuffle_yzx);
	__m128 const second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// Returns the reciprocal square root of the first component in all four lanes.
// One Newton step refines the initial estimate.
__forceinline __m128 physlib_triangle_raycast_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, k_physlib_splat_x);
}

struct s_physlib_triangle_hit_normal
{
	__m128 value;

	// Scales the normal to unit length. The shuffles repeat the squared z and y components
	// from lanes 2 and 1 so the first lane can sum all three squares.
	__forceinline void scale_to_unit_length()
	{
		__m128 const squares = _mm_mul_ps(value, value);
		__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
		value = _mm_mul_ps(physlib_triangle_raycast_inverse_sqrt(sum), value);
	}
};

struct s_physlib_convex_ray_output
{
	s_physlib_triangle_hit_normal normal;
	long key;
	float fraction;
};

// Returns whether the ray hits the triangle. The ray and the hit normal are in the triangle's local space.
// A hit writes the fraction along the ray, the unit normal and NONE for the key to output.
// Only a crossing closer than the hit already in output counts. A ray that starts on the plane and leaves it
// can hit at fraction zero. A ray that ends on the plane or lies in it misses.
// The unit normal faces the ray's start. A start on the plane gets the reversed face normal.
// @retail 0x2fcc80
s_physlib_convex_ray_result c_triangle_shape::cast_ray(s_physlib_convex_ray_input const *input, s_physlib_convex_ray_output *output) const
{
	s_physlib_convex_ray_result hit;
	__m128 normal = _mm_sub_ps(corners[1], corners[0]);
	normal = physlib_triangle_raycast_cross3(normal, _mm_sub_ps(corners[2], corners[0]));
	float const offset = physlib_vector_dot3(corners[0], normal);
	float const from_side = physlib_vector_dot3(normal, input->from) - offset;
	float const to_side = physlib_vector_dot3(normal, input->to) - offset;
	if (from_side * to_side >= 0.0f && (from_side != 0.0f || to_side == 0.0f))
	{
		hit.value = false;
		return hit;
	}
	{
		// The common scale of the two plane values cancels in the crossing fraction.
		float const fraction = from_side / (from_side - to_side);
		if (fraction < output->fraction)
		{
			float const length_squared = physlib_vector_dot3(normal, normal);
			// Each corner contributes a weight to the hit point. The three tests below compute the weights, each
			// multiplied by length_squared. The offsets to two corners give the weight of the third corner.
			// A weight as low as -0.0001
			// allows a hit just beyond the opposite edge.
			float const tolerance = length_squared * k_physlib_triangle_ray_minimum_weight;
			__m128 const f = _mm_set1_ps(fraction);
			__m128 const point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, f), input->from),
				_mm_mul_ps(f, input->to));
			__m128 const a = _mm_sub_ps(corners[0], point);
			__m128 const b = _mm_sub_ps(corners[1], point);
			if (physlib_vector_dot3(physlib_triangle_raycast_cross3(a, b), normal) >= tolerance)
			{
				__m128 const c = _mm_sub_ps(corners[2], point);
				if (physlib_vector_dot3(physlib_triangle_raycast_cross3(b, c), normal) >= tolerance
					&& physlib_vector_dot3(physlib_triangle_raycast_cross3(c, a), normal) >= tolerance)
				{
					output->fraction = fraction;
					if (!(from_side > 0.0f))
					{
						output->normal.value = _mm_xor_ps(normal, *(__m128 const *)g_physlib_vector_sign_mask);
					}
					else
					{
						output->normal.value = normal;
					}
					output->normal.scale_to_unit_length();
					// A shape collection replaces NONE with the key of the triangle it hit.
					output->key = NONE;
					hit.value = true;
					return hit;
				}
			}
		}
	}
	hit.value = false;
	return hit;
}
