// @flags /O2 /GL-
// Barycentric weights locate a point's projection on a triangle's plane. The convex penetration
// test uses them to choose a face and interpolate the contact point from its vertices.
// Each weight tells how much of one corner contributes to the projected point.
#include <xmmintrin.h>
#include "physlib_matrix_compare.h"
#include "physlib_triangle_coordinates.h"

// Sums x, y and z in the first lane only. The shuffle masks 0xaa and 0x55
// put z and y, respectively, in that lane.
__forceinline __m128 physlib_barycentric_sum_xyz(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, k_physlib_splat_z), _mm_add_ss(_mm_shuffle_ps(v, v, k_physlib_splat_y), v));
}

// Stores the dot product of the first three components of a and b in result.
// The two forms of the dot product match the original's code.
__forceinline void physlib_barycentric_store_dot3(float *result, __m128 const &a, __m128 const &b)
{
	_mm_store_ss(result, physlib_barycentric_sum_xyz(_mm_mul_ps(a, b)));
}

// Returns the same three-component dot product directly.
__forceinline float physlib_barycentric_dot3(__m128 const &a, __m128 const &b)
{
	float result;
	_mm_store_ss(&result, physlib_barycentric_sum_xyz(_mm_mul_ps(a, b)));
	return result;
}

// Writes the barycentric weights of the point's projection onto the triangle's plane.
// The weights correspond to corners a, b and c in order. They can be negative when the
// projection falls outside the triangle. A triangle with no area uses its longest edge.
// If all three vertices coincide, all three weights are zero.
// @retail 0x308260
void __cdecl physlib_triangle_get_barycentric_weights(__m128 const *point, __m128 const *corner_a, __m128 const *corner_b, __m128 const *corner_c, float *weights)
{
	__m128 const ab = _mm_sub_ps(*corner_a, *corner_b);
	__m128 const cb = _mm_sub_ps(*corner_c, *corner_b);
	float ab_squared;
	physlib_barycentric_store_dot3(&ab_squared, ab, ab);
	float cb_squared;
	physlib_barycentric_store_dot3(&cb_squared, cb, cb);
	float const edges_dot_product = physlib_barycentric_dot3(cb, ab);
	// The determinant is the square of twice the triangle's area.
	float const determinant = cb_squared * ab_squared - edges_dot_product * edges_dot_product;
	if (determinant > 0.0f)
	{
		float const inverse = 1.0f / determinant;
		__m128 const to_b = _mm_sub_ps(*corner_b, *point);
		float along_ab;
		physlib_barycentric_store_dot3(&along_ab, to_b, ab);
		float const along_cb = physlib_barycentric_dot3(to_b, cb);
		float const s = along_cb * edges_dot_product - along_ab * cb_squared;
		float const t = edges_dot_product * along_ab - along_cb * ab_squared;
		weights[0] = s * inverse;
		weights[1] = (determinant - s - t) * inverse;
		weights[2] = t * inverse;
	}
	else
	{
		// Project onto the line through the longest edge. The weights can extend past either end.
		// Ties favor the edge from corner_a to corner_c, then the edge from corner_a to corner_b.
		__m128 const ac = _mm_sub_ps(*corner_a, *corner_c);
		float const ac_squared = physlib_barycentric_dot3(ac, ac);
		if (ab_squared >= cb_squared)
		{
			if (ac_squared >= ab_squared)
			{
				weights[1] = 0.0f;
				if (ac_squared > 0.0f)
				{
					float const along = physlib_barycentric_dot3(_mm_sub_ps(*point, *corner_c), ac);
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
				float const along = physlib_barycentric_dot3(_mm_sub_ps(*point, *corner_b), ab);
				float const t = along / ab_squared;
				weights[0] = t;
				weights[1] = 1.0f - t;
				weights[2] = 0.0f;
			}
		}
		else if (ac_squared >= cb_squared)
		{
			float const along = physlib_barycentric_dot3(_mm_sub_ps(*point, *corner_c), ac);
			float const t = along / ac_squared;
			weights[0] = t;
			weights[1] = 0.0f;
			weights[2] = 1.0f - t;
		}
		else
		{
			float const along = physlib_barycentric_dot3(_mm_sub_ps(*point, *corner_b), cb);
			float const t = along / cb_squared;
			weights[0] = 0.0f;
			weights[2] = t;
			weights[1] = 1.0f - t;
		}
	}
}
