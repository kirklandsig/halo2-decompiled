// @flags /O2 /GL-
// Havok (third-party physics library): a convex shape whose vertices are kept
// four to a block, one lane each, copying its planes and its vertices, one
// vector each, out to a description.
#include <xmmintrin.h>
#include "havok_growable_array.h"

struct s_havok_rounded_shape_values
{
	long field_0;
	long field_4;
};

class c_havok_rounded_shape_view
{
public:
	void havok_shape_export_common_fields(s_havok_rounded_shape_values *out) const;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_hull_export_array, __m128);

struct s_havok_convex_hull_description : s_havok_rounded_shape_values
{
	s_havok_hull_export_array vertices;
	s_havok_hull_export_array planes;
};

// four vertices, one lane each
struct s_havok_hull_export_block
{
	__m128 x;
	__m128 y;
	__m128 z;
};

// one lane of a vector
inline float havok_hull_extract_lane(__m128 const &v, int lane)
{
	__m128 shuffled;
	switch (lane)
	{
	case 0:
		shuffled = _mm_shuffle_ps(v, v, 0x00);
		break;
	case 1:
		shuffled = _mm_shuffle_ps(v, v, 0x55);
		break;
	case 2:
		shuffled = _mm_shuffle_ps(v, v, 0xaa);
		break;
	default:
		shuffled = _mm_shuffle_ps(v, v, 0xff);
		break;
	}
	float value;
	_mm_store_ss(&value, shuffled);
	return value;
}

// copies count vectors
inline void havok_hull_copy_planes(__m128 *destination, __m128 const *source, int count)
{
	for (int i = 0; i < count; i++)
	{
		destination[i] = source[i];
	}
}

// a vector of three floats and a zero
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

class c_havok_hull_description_source
{
public:
	char unknown0[0x30];
	s_havok_hull_export_block *blocks;
	char unknown34[0xd0 - 0x34];
	int vertex_count;
	__m128 *planes;
	int planes_wanted;

	void havok_hull_export_description(s_havok_convex_hull_description *out) const;
};

// Copies the user value, radius and planes and unpacks the hull vertices into a description.
// @retail 0x2fd8d0
void c_havok_hull_description_source::havok_hull_export_description(s_havok_convex_hull_description *out) const
{
	((c_havok_rounded_shape_view const *)this)->havok_shape_export_common_fields(out);
	long capacity = out->planes.capacity_and_flags & 0x7fffffff;
	if (capacity < planes_wanted)
	{
		if ((out->planes.capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(out->planes.data, capacity * sizeof(__m128), 0x12);
		}
		int const wanted = planes_wanted;
		out->planes.data = (__m128 *)g_havok_block_allocator->allocate_block(wanted * sizeof(__m128), 0x12);
		out->planes.capacity_and_flags = planes_wanted;
	}
	out->planes.size = planes_wanted;
	havok_hull_copy_planes(out->planes.data, planes, planes_wanted);
	out->vertices.resize(vertex_count);
	for (int i = 0; i < vertex_count; i++)
	{
		int lane = i & 3;
		s_havok_hull_export_point point(havok_hull_extract_lane(blocks[i / 4].x, lane), havok_hull_extract_lane(blocks[i / 4].y, lane), havok_hull_extract_lane(blocks[i / 4].z, lane));
		out->vertices.data[i] = point.quad;
	}
}
