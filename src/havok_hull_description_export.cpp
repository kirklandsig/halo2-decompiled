// @flags /O2 /GL-
// Copies a convex hull into a hull description, from which a hull can be constructed again.
// A convex hull is the smallest convex shape enclosing its vertices.
// A hull description stores the user value, radius and face planes alongside one vector per vertex.

#include "havok_shape_export.h"
#include "havok_matrix_compare.h"
#include "havok_hull_export.h"
#include <xmmintrin.h>
#include "havok_growable_array.h"

#define k_havok_hull_block_vertex_count 4
#define k_havok_hull_block_lane_mask 3

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_hull_export_array, __m128);

// Export resizes both arrays. s_havok_default_hull_info initializes their storage and
// c_havok_hull_description_storage releases it. The constructor of c_shape_arrays in
// havok_convex_hull_construction.cpp builds a hull from a description. It reads no field after planes.size.
struct s_havok_convex_hull_description : s_havok_shape_export_values
{
	s_havok_hull_export_array vertices;
	s_havok_hull_export_array planes;
};

// Each block holds four vertices. The same lane in all three vectors gives one vertex.
struct s_havok_hull_export_block
{
	__m128 x;
	__m128 y;
	__m128 z;
};

// Returns one coordinate of the vertex in this lane. Each shuffle repeats it in all four lanes.
inline float havok_hull_extract_lane(__m128 const &vector, int lane)
{
	__m128 shuffled;
	switch (lane)
	{
	case 0:
		shuffled = _mm_shuffle_ps(vector, vector, k_havok_splat_x);
		break;
	case 1:
		shuffled = _mm_shuffle_ps(vector, vector, k_havok_splat_y);
		break;
	case 2:
		shuffled = _mm_shuffle_ps(vector, vector, k_havok_splat_z);
		break;
	default:
		shuffled = _mm_shuffle_ps(vector, vector, k_havok_splat_w);
		break;
	}
	float value;
	_mm_store_ss(&value, shuffled);
	return value;
}

inline void havok_hull_copy_planes(__m128 *destination, __m128 const *source, int count)
{
	for (int i = 0; i < count; i++)
	{
		destination[i] = source[i];
	}
}

// The fourth component of each exported position is zero.
union s_havok_hull_export_point
{
	__m128 quad;
	float xyz[4];

	s_havok_hull_export_point(float x, float y, float z)
	{
		xyz[0] = x;
		xyz[1] = y;
		xyz[2] = z;
		xyz[3] = 0;
	}
};

// Writes the hull's user value, radius, planes and vertices to a description whose two arrays are initialized.
// An array that is too small gets new storage. The planes are copied as they are. The hull keeps its vertices in
// blocks of four, and each vertex is put together from the same lane of a block's three vectors.
// The vertex count excludes unused lanes in the last block.
// @retail 0x2fd8d0
void c_havok_hull_description_source::havok_hull_export_description(s_havok_convex_hull_description *out) const
{
	// The common shape view names the user value and radius in shape_fields.
	((c_havok_shape_export_view const *)this)->havok_shape_export_common_fields(out);
	long capacity = out->planes.capacity_and_flags & k_havok_array_capacity_mask;
	if (capacity < plane_count)
	{
		if ((out->planes.capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(out->planes.data, capacity * sizeof(__m128), k_havok_array_block_tag);
		}
		int const allocation_count = plane_count;
		out->planes.data = (__m128 *)g_havok_block_allocator->allocate_block(
			allocation_count * sizeof(__m128), k_havok_array_block_tag);
		out->planes.capacity_and_flags = plane_count;
	}
	out->planes.size = plane_count;
	havok_hull_copy_planes(out->planes.data, planes, plane_count);
	out->vertices.resize(vertex_count);
	for (int i = 0; i < vertex_count; i++)
	{
		int lane = i & k_havok_hull_block_lane_mask;
		s_havok_hull_export_point point(
			havok_hull_extract_lane(blocks[i / k_havok_hull_block_vertex_count].x, lane),
			havok_hull_extract_lane(blocks[i / k_havok_hull_block_vertex_count].y, lane),
			havok_hull_extract_lane(blocks[i / k_havok_hull_block_vertex_count].z, lane));
		out->vertices.data[i] = point.quad;
	}
}
