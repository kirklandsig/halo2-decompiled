// @flags /O2 /GL-
// Havok (third-party physics library): the weights of a point against the
// three corners of a triangle; for a triangle with no area, the weights
// against the ends of its longest edge.
#include <xmmintrin.h>

// the sum of a vector's first three terms, in its first lane
__forceinline __m128 havok_barycentric_sum_xyz(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v));
}

// stores the dot product of two vectors' first three terms
__forceinline void havok_barycentric_store_dot3(float *result, __m128 const &a, __m128 const &b)
{
	_mm_store_ss(result, havok_barycentric_sum_xyz(_mm_mul_ps(a, b)));
}

// the dot product of two vectors' first three terms
__forceinline float havok_barycentric_dot3(__m128 const &a, __m128 const &b)
{
	float result;
	_mm_store_ss(&result, havok_barycentric_sum_xyz(_mm_mul_ps(a, b)));
	return result;
}

// Computes barycentric weights for a point using the longest edge if the triangle has no area.
// @retail 0x308260
void __cdecl havok_triangle_get_barycentric_weights(__m128 const *point, __m128 const *a, __m128 const *b, __m128 const *c, float *weights)
{
	__m128 const ab = _mm_sub_ps(*a, *b);
	__m128 const cb = _mm_sub_ps(*c, *b);
	float ab_squared;
	havok_barycentric_store_dot3(&ab_squared, ab, ab);
	float cb_squared;
	havok_barycentric_store_dot3(&cb_squared, cb, cb);
	float const cross = havok_barycentric_dot3(cb, ab);
	float const determinant = cb_squared * ab_squared - cross * cross;
	if (determinant > 0.0f)
	{
		float const inverse = 1.0f / determinant;
		__m128 const to_b = _mm_sub_ps(*b, *point);
		float along_ab;
		havok_barycentric_store_dot3(&along_ab, to_b, ab);
		float const along_cb = havok_barycentric_dot3(to_b, cb);
		float const s = along_cb * cross - along_ab * cb_squared;
		float const t = cross * along_ab - along_cb * ab_squared;
		weights[0] = s * inverse;
		weights[1] = (determinant - s - t) * inverse;
		weights[2] = t * inverse;
	}
	else
	{
		__m128 const ac = _mm_sub_ps(*a, *c);
		float const ac_squared = havok_barycentric_dot3(ac, ac);
		if (ab_squared >= cb_squared)
		{
			if (ac_squared >= ab_squared)
			{
				weights[1] = 0.0f;
				if (ac_squared > 0.0f)
				{
					float const along = havok_barycentric_dot3(_mm_sub_ps(*point, *c), ac);
					float const t = along / ac_squared;
					weights[0] = t;
					weights[2] = 1.0f - t;
				}
				else
				{
					weights[0] = 0.0f;
					weights[2] = 0.0f;
				}
			}
			else
			{
				float const along = havok_barycentric_dot3(_mm_sub_ps(*point, *b), ab);
				float const t = along / ab_squared;
				weights[0] = t;
				weights[1] = 1.0f - t;
				weights[2] = 0.0f;
			}
		}
		else if (ac_squared >= cb_squared)
		{
			float const along = havok_barycentric_dot3(_mm_sub_ps(*point, *c), ac);
			float const t = along / ac_squared;
			weights[0] = t;
			weights[1] = 0.0f;
			weights[2] = 1.0f - t;
		}
		else
		{
			float const along = havok_barycentric_dot3(_mm_sub_ps(*point, *b), cb);
			float const t = along / cb_squared;
			weights[0] = 0.0f;
			weights[2] = t;
			weights[1] = 1.0f - t;
		}
	}
}
