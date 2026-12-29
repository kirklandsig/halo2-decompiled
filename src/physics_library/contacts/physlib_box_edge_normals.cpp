// @flags /O2 /GL-
// Finds the direction that separates an edge of one box from an edge of another. physlib_box_select_contact_feature
// uses its signs to pick which of the parallel edges to test.
#include "physlib_box_contact_candidate.h"
#include "physlib_shuffle_orders.h"

// Flips the signs of a vector's components. Defined in
// src/physics_library/contacts/physlib_triangle_distance_queries.cpp.
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// The axis (0 to 2) that the edge of each box runs along, and the direction found for them: normal in the
// first box's frame, local_normal in the second box's. This is a view of s_physlib_box_contact_candidate. The two
// directions go into its first_point and second_point. Its own normal, face_sign and separation stay unchanged.
struct s_physlib_edge_axis_pair
{
	__m128 normal;
	__m128 local_normal;
	char contact_normal_sign_and_separation[0x18];
	unsigned short first_axis_index;
	unsigned short second_axis_index;
};

// Takes the cross product of the two edges' axes, turns it toward the second box, and gives it in the frames
// of both boxes. The result is not brought to unit length. The offset from the first box's center to the second's
// decides the sign.
// @retail 0x306e70
void c_physlib_box_edge_normals::physlib_box_orient_edge_normal(s_physlib_edge_axis_pair *edge_pair) const
{
	__m128 first_axis = _mm_setzero_ps();
	first_axis.m128_f32[edge_pair->first_axis_index] = 1.0f;
	__m128 const second_axis = axes[edge_pair->second_axis_index];
	__m128 normal = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first_axis, first_axis, k_shuffle_yzx), _mm_shuffle_ps(second_axis, second_axis, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(first_axis, first_axis, k_shuffle_zxy), _mm_shuffle_ps(second_axis, second_axis, k_shuffle_yzx)));
	__m128 const product = _mm_mul_ps(normal, first_frame_center_offset);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	if (dot < 0.0f)
	{
		normal = _mm_xor_ps(normal, *(__m128 const *)g_physlib_vector_sign_mask);
	}
	// Transform the normal into the second box's frame using the transpose of axes.
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	edge_pair->normal = normal;
	edge_pair->local_normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(normal, normal, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(normal, normal, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(normal, normal, k_physlib_splat_z)));
}
