// @flags /O2 /GL-
// A ray can hit either side of a triangle. The test uses the plane and edges through the three
// corners and ignores the triangle's collision radius.
#include "triangle_shape.h"

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];
extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

struct s_havok_convex_ray_input
{
	__m128 from;
	__m128 to;
};

__forceinline float havok_triangle_raycast_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

__forceinline __m128 havok_triangle_raycast_cross3(__m128 const &a, __m128 const &b)
{
	__m128 const b_yzx = _mm_shuffle_ps(b, b, 0xc9);
	__m128 const b_zxy = _mm_shuffle_ps(b, b, 0xd2);
	__m128 const a_zxy = _mm_shuffle_ps(a, a, 0xd2);
	__m128 const a_yzx = _mm_shuffle_ps(a, a, 0xc9);
	__m128 const second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// One Newton step refines the reciprocal square root of the first component for use in all four.
__forceinline __m128 havok_triangle_raycast_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

struct s_havok_triangle_hit_normal
{
	__m128 value;

	__forceinline void scale_to_unit_length()
	{
		__m128 const squares = _mm_mul_ps(value, value);
		__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		value = _mm_mul_ps(havok_triangle_raycast_inverse_sqrt(sum), value);
	}
};

struct s_havok_convex_ray_output
{
	s_havok_triangle_hit_normal normal;
	long key;
	float fraction;
};

// Only a crossing closer than the current hit counts. A ray that starts on the plane and leaves it
// can hit at fraction zero. A ray that ends on the plane or lies in it misses.
// The unit normal faces the ray's start. A start on the plane gets the reversed face normal.
// @retail 0x2fcc80
s_havok_convex_ray_result c_triangle_shape::cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const
{
	s_havok_convex_ray_result hit;
	__m128 normal = _mm_sub_ps(corners[1], corners[0]);
	normal = havok_triangle_raycast_cross3(normal, _mm_sub_ps(corners[2], corners[0]));
	float const offset = havok_triangle_raycast_dot3(corners[0], normal);
	float const from_side = havok_triangle_raycast_dot3(normal, input->from) - offset;
	float const to_side = havok_triangle_raycast_dot3(normal, input->to) - offset;
	if (from_side * to_side >= 0.0f && (from_side != 0.0f || to_side == 0.0f))
	{
		hit.value = false;
		return hit;
	}
	{
		float const fraction = from_side / (from_side - to_side);
		if (fraction < output->fraction)
		{
			float const length_squared = havok_triangle_raycast_dot3(normal, normal);
			// Each edge allows a barycentric weight as low as -0.0001.
			float const tolerance = length_squared * -0.0001f;
			__m128 const f = _mm_set1_ps(fraction);
			__m128 const point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, f), input->from),
				_mm_mul_ps(f, input->to));
			__m128 const a = _mm_sub_ps(corners[0], point);
			__m128 const b = _mm_sub_ps(corners[1], point);
			if (havok_triangle_raycast_dot3(havok_triangle_raycast_cross3(a, b), normal) >= tolerance)
			{
				__m128 const c = _mm_sub_ps(corners[2], point);
				if (havok_triangle_raycast_dot3(havok_triangle_raycast_cross3(b, c), normal) >= tolerance
					&& havok_triangle_raycast_dot3(havok_triangle_raycast_cross3(c, a), normal) >= tolerance)
				{
					output->fraction = fraction;
					if (!(from_side > 0.0f))
					{
						output->normal.value = _mm_xor_ps(normal, *(__m128 const *)g_havok_vector_sign_mask);
					}
					else
					{
						output->normal.value = normal;
					}
					output->normal.scale_to_unit_length();
					// A triangle has no child key. A tree cast supplies the triangle's key on a hit.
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
