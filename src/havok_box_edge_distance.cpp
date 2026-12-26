// @flags /O2 /GL-
// Havok (third-party physics library): finds where an edge of one box and an edge of another come closest to
// each other, and whether that makes a contact.
#include "havok_box_corners.h"
#include <math.h>
#include <xmmintrin.h>

#define k_havok_box_edge_axis_mask 0xf
#define k_havok_box_edge_corner_mask 0xf0

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// The fraction of each edge excluded at either end. It is a variable and not a constant, as in the original.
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

// The query holds both boxes' half extents and the second box's transform in the first box's frame.
// tolerance is the caller's contact distance. The query constructor sets minimum_length to 0.01.
// It bounds the length of the cross product of half the first edge with the full second edge,
// so the rejection of nearly parallel edges depends on the lengths of both edges.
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

// The keys start the first edge at its positive end and the second at its negative end. Each closest
// point must lie more than g_havok_box_edge_epsilon of the edge length from either end. On success
// the normal points from the second box toward the first and second_point stays untouched.
// @retail 0x306f80
s_havok_box_feature_result c_havok_box_contact_generator::havok_box_find_edge_contact(s_havok_box_contact_candidate *feature)
{
	// Decode both edges' axes and starting corners, and place the second edge in the first box's frame.
	int const first_axis = feature->kind & k_havok_box_edge_axis_mask;
	__m128 const first_signs = *(__m128 const *)((feature->kind & k_havok_box_edge_corner_mask) + (char const *)g_havok_box_contact_sign_table);
	int const second_axis = k_havok_box_edge_axis_mask & feature->second_edge_key;
	__m128 first_corner = _mm_mul_ps(first_signs, first_half_extents);
	__m128 const second_local = _mm_mul_ps(*(__m128 const *)((char const *)g_havok_box_contact_sign_table
		+ (feature->second_edge_key & k_havok_box_edge_corner_mask)), second_half_extents);
	__m128 second_edge = _mm_mul_ps(havok_box_edge_broadcast_length(
		second_half_extents.m128_f32[second_axis] + second_half_extents.m128_f32[second_axis]), axes[second_axis]);
	__m128 start_offset = _mm_sub_ps(_mm_add_ps(_mm_add_ps(
		_mm_mul_ps(axes[0], _mm_shuffle_ps(second_local, second_local, 0x00)),
		_mm_mul_ps(axes[1], _mm_shuffle_ps(second_local, second_local, 0x55))),
		_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(second_local, second_local, 0xaa)), position)), first_corner);

	// Each parameter runs from 0 at the starting corner to 1 at the other end. The endpoint tests
	// use the first parameter scaled by the determinant and the second by the squared second edge cross_length.
	float const signed_first_length = first_half_extents.m128_f32[first_axis] * -2.0f;
	float const edges_dot = signed_first_length * second_edge.m128_f32[first_axis];
	float const second_length_squared = second_half_extents.m128_f32[second_axis] * second_half_extents.m128_f32[second_axis] * 4.0f;
	float const second_edge_dot_offset = havok_box_edge_first_component(havok_box_edge_dot3(second_edge, start_offset));
	float const determinant = (float)fabs(second_length_squared * (signed_first_length * signed_first_length) - edges_dot * edges_dot);
	float first_parameter = second_length_squared * (signed_first_length * start_offset.m128_f32[first_axis]) - second_edge_dot_offset * edges_dot;
	if (!(g_havok_box_edge_epsilon * determinant >= first_parameter))
	{
		float const max_parameter = 1.0f - g_havok_box_edge_epsilon;
		if (!(max_parameter * determinant <= first_parameter))
		{
			first_parameter = first_parameter / determinant;
			float const scaled_second_parameter = first_parameter * edges_dot - second_edge_dot_offset;
			if (!(scaled_second_parameter <= second_length_squared * g_havok_box_edge_epsilon))
			{
				if (!(scaled_second_parameter >= second_length_squared * max_parameter))
				{
					// Locate the closest point on the first edge and build a unit separating normal.
					first_corner.m128_f32[first_axis] = first_parameter * signed_first_length + first_corner.m128_f32[first_axis];
					__m128 first_direction = _mm_setzero_ps();
					first_direction.m128_f32[first_axis] = signed_first_length * 0.5f;
					__m128 const normal = havok_box_edge_cross(first_direction, second_edge);
					__m128 const length_squared = havok_box_edge_dot3(normal, normal);
					__m128 const inverse_length = havok_box_edge_inverse_sqrt(length_squared);
					__m128 unit_normal = _mm_mul_ps(inverse_length, normal);
					float const cross_length = havok_box_edge_first_component(_mm_mul_ss(length_squared, inverse_length));
					if (!(cross_length < minimum_length))
					{
						// Orient the normal outward from the first box and test separation against tolerance.
						if (havok_box_edge_first_component(havok_box_edge_dot3(unit_normal, first_signs)) < 0.0f)
						{
							unit_normal = _mm_xor_ps(unit_normal, *(__m128 const *)g_havok_vector_sign_mask);
						}
						// The signed distance is negative for penetration.
						__m128 const distance = havok_box_edge_dot3(unit_normal, start_offset);
						if (!(havok_box_edge_first_component(distance) > tolerance))
						{
							feature->first_point = first_corner;
							feature->normal = _mm_xor_ps(unit_normal, *(__m128 const *)g_havok_vector_sign_mask);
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