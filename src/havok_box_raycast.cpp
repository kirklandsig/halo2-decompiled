// @flags /O2 /GL-
// Havok (third-party physics library): casts a segment against a box around the origin by clipping it with
// each face that it crosses.
#include <xmmintrin.h>

#define k_havok_vector_xyz_mask 7
#define k_havok_axis_last_offset 8
#define k_havok_axis_component_stride 4

enum
{
	k_havok_box_axis_count = 3,
	k_havok_vector_lane_count = 4,
	k_havok_axis_x_mask = 1,
	k_havok_axis_y_mask = 2,
	k_havok_axis_z_mask = 4,
	_havok_box_part_none = -1
};

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[k_havok_vector_lane_count] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// Whether a cast hit. It is a struct with a constructor to match the original's code, which returns it
// through a hidden pointer.
struct s_havok_box_cast_result
{
	char value;

	s_havok_box_cast_result(bool value_) : value((char)value_) {}
};

struct s_havok_box_cast_segment
{
	__m128 start;
	__m128 end;
};

// Where a cast hit: the normal of the surface, the part that was hit and the fraction of the segment
// travelled. Before the cast, fraction holds the greatest fraction that still counts as a hit.
struct s_havok_box_ray_hit
{
	__m128 normal;
	long part;
	float fraction;
};

// The cast uses the half extents of c_box_shape and ignores its rounding radius.
class c_havok_box_ray_query
{
public:
	char unknown0[0x10];
	__m128 half_extents;

	s_havok_box_cast_result havok_box_cast_ray(s_havok_box_cast_segment const *segment, s_havok_box_ray_hit *hit) const;
};

// Returns true and fills the hit on entry. A start strictly inside misses, but a start on a face
// can hit at fraction zero when moving inward. Both endpoints on or beyond the same face miss.
// A hit sets part to _havok_box_part_none because the box has no separate parts.
// @retail 0x2fe550
s_havok_box_cast_result c_havok_box_ray_query::havok_box_cast_ray(s_havok_box_cast_segment const *segment, s_havok_box_ray_hit *hit) const
{
	__m128 const extents = half_extents;
	__m128 const negative_extents = _mm_xor_ps(extents, *(__m128 const *)g_havok_vector_sign_mask);
	int const start_above = _mm_movemask_ps(_mm_cmple_ps(extents, segment->start)) & k_havok_vector_xyz_mask;
	int const start_below = _mm_movemask_ps(_mm_cmple_ps(segment->start, negative_extents)) & k_havok_vector_xyz_mask;
	int const end_above = _mm_movemask_ps(_mm_cmple_ps(extents, segment->end)) & k_havok_vector_xyz_mask;
	int const end_below = _mm_movemask_ps(_mm_cmple_ps(segment->end, negative_extents)) & k_havok_vector_xyz_mask;
	if ((start_above & end_above) != 0 || (start_below & end_below) != 0 || (start_below | start_above) == 0)
	{
		return s_havok_box_cast_result(false);
	}
	__m128 normal;
	int const axis_bits[k_havok_box_axis_count] = {k_havok_axis_x_mask, k_havok_axis_y_mask, k_havok_axis_z_mask};
	float enter = 0.0f;
	float side = 1.0f;
	int crossed = end_above | start_above;
	int entry_faces = start_above;
	float leave = hit->fraction;
	// Check positive faces first, then negative faces. A start on or beyond a face sets a lower
	// bound on the entry fraction. An end on or beyond a face sets an upper bound on the exit.
	// Visit z, y, x in each pass. Equal entry fractions give the normal of the last face visited.
	// axis_byte_offset selects the same axis in the masks, the endpoints and the normal.
	// The inner loop is written this way to match the original's code.
	for (int pass = 1; pass >= 0; pass--)
	{
		char const *const end_point = (char const *)&segment->end;
		for (int axis_byte_offset = k_havok_axis_last_offset;;)
		{
			if ((crossed & *(int const *)((char const *)&axis_bits + axis_byte_offset)) == 0)
			{
				if ((axis_byte_offset -= k_havok_axis_component_stride) < 0)
				{
					side = -1.0f;
					break;
				}
				continue;
			}
			float const negative_extent = *(float const *)((char const *)&negative_extents + axis_byte_offset);
			float const start_distance = side * *(float const *)((char const *)&segment->start + axis_byte_offset) + negative_extent;
			float const end_distance = side * *(float const *)(end_point + axis_byte_offset) + negative_extent;
			float const fraction = start_distance / (start_distance - end_distance);
			if ((entry_faces & *(int const *)((char const *)&axis_bits + axis_byte_offset)) != 0)
			{
				if (fraction >= enter)
				{
					enter = fraction;
					normal = _mm_setzero_ps();
					*(float *)((char *)&normal + axis_byte_offset) = side;
				}
			}
			else if (!(leave < fraction))
			{
				leave = fraction;
			}
			if (leave < enter)
			{
				return s_havok_box_cast_result(false);
			}
			if ((axis_byte_offset -= k_havok_axis_component_stride) < 0)
			{
				side = -1.0f;
				break;
			}
		}
		crossed = end_below | start_below;
		entry_faces = start_below;
	}
	hit->normal = normal;
	hit->fraction = enter;
	hit->part = _havok_box_part_none;
	return s_havok_box_cast_result(true);
}
