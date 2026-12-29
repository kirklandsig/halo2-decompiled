// @flags /O2 /GL-
// Finds where an edge of one box and an edge of another come closest to each other, and whether that makes a contact.
#include "physlib_matrix_compare.h"
#include "physlib_box_manifold_entry.h"
#include "physlib_box_contact_candidate.h"
#include "sphere_box_contact.h"
#include "physlib_box_corners.h"
#include "physlib_shuffle_orders.h"
#include <math.h>
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask,
	k_physlib_float_sign_mask, k_physlib_float_sign_mask
};

// The fraction of each edge excluded at either end. It is a variable and not a constant, as in the original.
float g_physlib_box_edge_epsilon = 1.1920929e-07f;

// Copies a float into all four components of a vector.
inline __m128 physlib_box_edge_broadcast_length(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Gives the dot product of the first three components, in the first component of the result.
__forceinline __m128 physlib_box_edge_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	return _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z), _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product));
}

// Returns the scalar in the first lane (the x component).
__forceinline float physlib_box_edge_first_component(__m128 const &value)
{
	float result;
	_mm_store_ss(&result, value);
	return result;
}

// Returns the cross product of the two edge directions.
__forceinline __m128 physlib_box_edge_cross(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx)));
}

// Gives one over the square root of the first component, in all four components: the processor's estimate,
// refined by one Newton step.
__forceinline __m128 physlib_box_edge_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, k_physlib_splat_x);
}

// Returns true if the closest points lie inside both edges, the cross product of half the first
// edge and the full second edge is long enough and the signed separation is at most the tolerance.
// On success it stores the point on the first edge, the separation and the normal from the
// second box toward the first. second_point stays untouched.
//
// On entry feature->face_axis_or_first_edge holds the key of the first edge and feature->second_edge_key that of the second.
// Bits 0 to 3 of a key give the edge's axis and bits 4 to 6 its starting corner.
// The keys start the first edge at its positive end and the second at its negative end. Each closest
// point must lie more than g_physlib_box_edge_epsilon times its edge length from either end.
// @retail 0x306f80
s_physlib_box_feature_result c_physlib_box_contact_generator::physlib_box_find_edge_contact(s_physlib_box_contact_candidate *feature)
{
	// Decode both edges' axes and starting corners, and place the second edge in the first box's frame.
	// The packed corner bits already give a byte offset into the table of 16-byte sign vectors.
	int const first_axis = feature->face_axis_or_first_edge & k_physlib_box_edge_axis_mask;
	__m128 const first_signs =
		*(__m128 const *)((feature->face_axis_or_first_edge & k_physlib_box_corner_row_offset_mask)
		+ (char const *)g_physlib_box_contact_sign_table);
	int const second_axis = k_physlib_box_edge_axis_mask & feature->second_edge_key;
	__m128 first_edge_point = _mm_mul_ps(first_signs, first_extents);
	__m128 const second_local = _mm_mul_ps(*(__m128 const *)((char const *)g_physlib_box_contact_sign_table
		+ (feature->second_edge_key & k_physlib_box_corner_row_offset_mask)), second_extents);
	__m128 second_edge = _mm_mul_ps(physlib_box_edge_broadcast_length(
		second_extents.m128_f32[second_axis] + second_extents.m128_f32[second_axis]), axes[second_axis]);
	__m128 start_offset = _mm_sub_ps(_mm_add_ps(_mm_add_ps(
		_mm_mul_ps(axes[0], _mm_shuffle_ps(second_local, second_local, k_physlib_splat_x)),
		_mm_mul_ps(axes[1], _mm_shuffle_ps(second_local, second_local, k_physlib_splat_y))),
		_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(second_local, second_local, k_physlib_splat_z)), position)), first_edge_point);

	// Each parameter runs from 0 at the starting corner to 1 at the other end. The endpoint tests
	// use the first parameter scaled by the determinant and the second by the squared second edge length.
	float const signed_first_length = first_extents.m128_f32[first_axis] * -2.0f;
	float const edges_dot = signed_first_length * second_edge.m128_f32[first_axis];
	float const second_length_squared = second_extents.m128_f32[second_axis] * second_extents.m128_f32[second_axis] * 4.0f;
	float const second_edge_dot_offset =
		physlib_box_edge_first_component(physlib_box_edge_dot3(second_edge, start_offset));
	float const determinant = (float)fabs(second_length_squared * (signed_first_length * signed_first_length) - edges_dot * edges_dot);
	float first_parameter = second_length_squared * (signed_first_length * start_offset.m128_f32[first_axis]) - second_edge_dot_offset * edges_dot;
	if (!(g_physlib_box_edge_epsilon * determinant >= first_parameter))
	{
		float const max_parameter = 1.0f - g_physlib_box_edge_epsilon;
		if (!(max_parameter * determinant <= first_parameter))
		{
			first_parameter = first_parameter / determinant;
			float const scaled_second_parameter = first_parameter * edges_dot - second_edge_dot_offset;
			if (!(scaled_second_parameter <= second_length_squared * g_physlib_box_edge_epsilon))
			{
				if (!(scaled_second_parameter >= second_length_squared * max_parameter))
				{
					// Locate the closest point on the first edge and build a unit separating normal.
					first_edge_point.m128_f32[first_axis] = first_parameter * signed_first_length + first_edge_point.m128_f32[first_axis];
					__m128 first_direction = _mm_setzero_ps();
					first_direction.m128_f32[first_axis] = signed_first_length * 0.5f;
					__m128 const normal = physlib_box_edge_cross(first_direction, second_edge);
					__m128 const length_squared = physlib_box_edge_dot3(normal, normal);
					__m128 const inverse_length = physlib_box_edge_inverse_sqrt(length_squared);
					__m128 unit_normal = _mm_mul_ps(inverse_length, normal);
					float const cross_length = physlib_box_edge_first_component(_mm_mul_ss(length_squared, inverse_length));
					if (!(cross_length < minimum_length))
					{
						// Orient the normal outward from the first box and test separation against tolerance.
						if (physlib_box_edge_first_component(physlib_box_edge_dot3(unit_normal, first_signs)) < 0.0f)
						{
							unit_normal = _mm_xor_ps(unit_normal, *(__m128 const *)g_physlib_vector_sign_mask);
						}
						// The signed distance is negative for penetration.
						__m128 const distance = physlib_box_edge_dot3(unit_normal, start_offset);
						if (!(physlib_box_edge_first_component(distance) > contact_tolerance))
						{
							feature->first_point = first_edge_point;
							feature->normal = _mm_xor_ps(unit_normal, *(__m128 const *)g_physlib_vector_sign_mask);
							feature->separation = physlib_box_edge_first_component(distance);
							return s_physlib_box_feature_result(true);
						}
					}
				}
			}
		}
	}
	return s_physlib_box_feature_result(false);
}
