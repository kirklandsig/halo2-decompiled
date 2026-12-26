// @flags /O2 /GL-
// Havok (third-party physics library): finds the direction that separates an edge of one box from an edge of
// another. havok_box_select_contact_feature uses its signs to pick which of the parallel edges to test.
#include <xmmintrin.h>

// Flips the signs of a vector's components. Defined in src/havok_triangle_distance_queries.cpp.
extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// The axis (0 to 2) that the edge of each box runs along, and the direction found for them: normal in the
// first box's frame, local_normal in the second box's.
struct s_havok_edge_axis_pair
{
	__m128 normal;
	__m128 local_normal;
	char unknown20[0x18];
	unsigned short own_axis;
	unsigned short other_axis;
};

// The part of a box pair's query with the second box's transform in the first box's frame; direction is the
// second box's centre in that frame.
class c_havok_box_edge_normals
{
public:
	char unknown0[0x70];
	__m128 axes[3];
	__m128 position;
	__m128 direction;

	void havok_box_orient_edge_normal(s_havok_edge_axis_pair *edge_pair) const;
};

// Takes the cross product of the two edges' axes, turns it toward the second box, and gives it in the frames
// of both boxes. The result is not brought to unit length.
// @retail 0x306e70
void c_havok_box_edge_normals::havok_box_orient_edge_normal(s_havok_edge_axis_pair *edge_pair) const
{
	__m128 first_axis = _mm_setzero_ps();
	first_axis.m128_f32[edge_pair->own_axis] = 1.0f;
	__m128 const second_axis = axes[edge_pair->other_axis];
	__m128 normal = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first_axis, first_axis, 0xc9), _mm_shuffle_ps(second_axis, second_axis, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(first_axis, first_axis, 0xd2), _mm_shuffle_ps(second_axis, second_axis, 0xc9)));
	__m128 const product = _mm_mul_ps(normal, direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	if (dot < 0.0f)
	{
		normal = _mm_xor_ps(normal, *(__m128 const *)g_havok_vector_sign_mask);
	}
	// Transform the normal into the second box's frame using the transpose of axes.
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	edge_pair->normal = normal;
	edge_pair->local_normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(normal, normal, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(normal, normal, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(normal, normal, 0xaa)));
}
