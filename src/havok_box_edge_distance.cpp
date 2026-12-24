// @flags /O2 /GL-
// Havok (third-party physics library): finds where an edge of one box and an edge of another come closest to
// each other, and whether that makes a contact.
#include "havok_box_corners.h"
#include <math.h>
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// The difference between 1 and the next larger float. It is a variable and not a constant, as in the
// original.
float g_havok_box_edge_epsilon = 1.1920929e-07f;

struct s_havok_box_feature_result
{
	bool value;

	s_havok_box_feature_result(bool value_)
	{
		value = value_;
	}
};

// A contact of two edges in the first box's frame: the point on the first box's edge, the normal and the
// distance. kind and second_edge_key name the edges of the first and the second box: the axis the edge runs
// along in bits 0 to 3 and a corner it starts from in bits 4 to 6 (a set bit is the negative end of an axis).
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

// Copies a float into all four components of a vector.
inline __m128 havok_box_edge_broadcast_length(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Gives the dot product of the first three components, in the first component of the result.
__forceinline __m128 havok_box_edge_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	return _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product));
}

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

// Gives one over the square root of the first component, in all four components: the processor's estimate,
// refined by one Newton step.
__forceinline __m128 havok_box_edge_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

// The query of a pair of boxes: their half extents, the distance within which they count as touching
// (tolerance), the least length the cross product of two edges must have for them not to count as parallel
// (minimum_length), and the second box's transform in the first box's frame.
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

// Finds the contact of the two edges that kind and second_edge_key name. There is none when the closest
// points are not strictly inside both edges, the edges are parallel, or the distance is above the tolerance;
// the distance is negative where the boxes overlap. The normal written points from the second box toward the
// first, and second_point is left as it was. The keys must name the corner at the positive end of the first
// box's edge and the one at the negative end of the second's.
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