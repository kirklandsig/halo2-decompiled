// @flags /O2 /GL-
// Havok (third-party physics library): the closest points of an edge of one
// box and an edge of another (each picked by its axis and the signs of a
// corner): found only where both edges' closest points lie strictly inside
// the edges, the edges are not parallel, and the boxes are within the
// tolerance; the normal points away from the first box.
#include "havok_box_corners.h"
#include <math.h>
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// the smallest step from one, kept in the data section
float g_havok_box_edge_epsilon = 1.1920929e-07f;

struct s_havok_box_feature_result
{
	bool value;

	s_havok_box_feature_result(bool value_)
	{
		value = value_;
	}
};

// the closest points of two features, their normal and distance, and the
// features' keys: the low nibble an axis, the high nibble a corner
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	char unknown30[0x34 - 0x30];
	float distance;
	unsigned short kind;
	unsigned short second_edge_key;
};

// a vector of four copies of a float
inline __m128 havok_box_edge_broadcast_length(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// the dot product of two vectors' first three terms, in the first term
__forceinline __m128 havok_box_edge_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	return _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product));
}

// the first term of a vector
__forceinline float havok_box_edge_first_component(__m128 const &value)
{
	float result;
	_mm_store_ss(&result, value);
	return result;
}

__forceinline __m128 havok_box_edge_cross(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
}

// one over the square root of the first term, refined by a Newton step, in
// all four terms
__forceinline __m128 havok_box_edge_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

// a pair of boxes: their half extents, the tolerances, and the second box's
// placement in the first's frame
class c_havok_box_contact_generator
{
public:
	char unknown0[0x20];
	__m128 first_half_extents;
	__m128 second_half_extents;
	char unknown40[0x60 - 0x40];
	float tolerance;
	float minimum_length;
	char unknown68[0x70 - 0x68];
	__m128 axes[3];
	__m128 position;

	s_havok_box_feature_result havok_box_find_edge_contact(s_havok_box_contact_candidate *feature);
};

// Finds a contact within tolerance when the closest points lie inside two nonparallel box edges.
// @retail 0x306f80
s_havok_box_feature_result c_havok_box_contact_generator::havok_box_find_edge_contact(s_havok_box_contact_candidate *feature)
{
	int const first_axis = feature->kind & 0xf;
	__m128 const first_signs = *(__m128 const *)((feature->kind & 0xf0) + (char const *)g_havok_box_contact_sign_table);
	int const second_axis = 0xf & feature->second_edge_key;
	__m128 first_corner = _mm_mul_ps(first_signs, first_half_extents);
	__m128 const second_local = _mm_mul_ps(*(__m128 const *)((char const *)g_havok_box_contact_sign_table + (feature->second_edge_key & 0xf0)), second_half_extents);
	__m128 second_edge = _mm_mul_ps(havok_box_edge_broadcast_length(second_half_extents.m128_f32[second_axis] + second_half_extents.m128_f32[second_axis]), axes[second_axis]);
	__m128 between = _mm_sub_ps(_mm_add_ps(_mm_add_ps(
		_mm_mul_ps(axes[0], _mm_shuffle_ps(second_local, second_local, 0x00)),
		_mm_mul_ps(axes[1], _mm_shuffle_ps(second_local, second_local, 0x55))),
		_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(second_local, second_local, 0xaa)), position)), first_corner);
	float const first_edge = first_half_extents.m128_f32[first_axis] * -2.0f;
	float const along = first_edge * second_edge.m128_f32[first_axis];
	float const second_squared = second_half_extents.m128_f32[second_axis] * second_half_extents.m128_f32[second_axis] * 4.0f;
	float const second_along = havok_box_edge_first_component(havok_box_edge_dot3(second_edge, between));
	float const determinant = (float)fabs(second_squared * (first_edge * first_edge) - along * along);
	float t = second_squared * (first_edge * between.m128_f32[first_axis]) - second_along * along;
	if (!(g_havok_box_edge_epsilon * determinant >= t))
	{
		float const most = 1.0f - g_havok_box_edge_epsilon;
		if (!(most * determinant <= t))
		{
			t = t / determinant;
			float const s = t * along - second_along;
			if (!(s <= second_squared * g_havok_box_edge_epsilon))
			{
				if (!(s >= second_squared * most))
				{
					first_corner.m128_f32[first_axis] = t * first_edge + first_corner.m128_f32[first_axis];
					__m128 first_direction = _mm_setzero_ps();
					first_direction.m128_f32[first_axis] = first_edge * 0.5f;
					__m128 const normal = havok_box_edge_cross(first_direction, second_edge);
					__m128 const length_squared = havok_box_edge_dot3(normal, normal);
					__m128 const inverse = havok_box_edge_inverse_sqrt(length_squared);
					__m128 unit = _mm_mul_ps(inverse, normal);
					float const length = havok_box_edge_first_component(_mm_mul_ss(length_squared, inverse));
					if (!(length < minimum_length))
					{
						if (havok_box_edge_first_component(havok_box_edge_dot3(unit, first_signs)) < 0.0f)
						{
							unit = _mm_xor_ps(unit, *(__m128 const *)g_havok_vector_sign_mask);
						}
						__m128 const distance = havok_box_edge_dot3(unit, between);
						if (!(havok_box_edge_first_component(distance) > tolerance))
						{
							feature->first_point = first_corner;
							feature->normal = _mm_xor_ps(unit, *(__m128 const *)g_havok_vector_sign_mask);
							feature->distance = havok_box_edge_first_component(distance);
							return s_havok_box_feature_result(true);
						}
					}
				}
			}
		}
	}
	return s_havok_box_feature_result(false);
}