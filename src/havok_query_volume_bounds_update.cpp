// @flags /O2 /GL-
// Applying a description ignores small changes in the bounds. Setting the corners directly
// skips that test. Only box volumes in a world update their overlaps.

#include "placed_query_shape.h"

// The mask clears the sign bit in each lane.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// Test each coordinate independently and ignore the fourth lane.
inline bool havok_volume_corner_is_close(__m128 const &a, __m128 const &b, float tolerance)
{
	return (_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance),
		_mm_and_ps(_mm_sub_ps(a, b), *(__m128 const *)havok_vector_absolute_mask))) & 7) == 0;
}

// Both classes write the same box bounds, either from a description or from two corners.
class c_havok_box_volume_writer : public c_havok_box_query_volume
{
public:
	void havok_bounds_volume_apply_description(void const *description);
};

class c_havok_query_bounds_volume : public c_havok_box_query_volume
{
public:
	void havok_bounds_volume_set_corners(__m128 const *replacement_bounds);
};

// The filter and properties take effect even when both corners stay within tolerance.
// @retail 0x30aff0
void c_havok_box_volume_writer::havok_bounds_volume_apply_description(void const *info)
{
	c_contact_query_bounds_info const *description = (c_contact_query_bounds_info const *)info;
	((c_havok_object_property_view *)this)->havok_world_object_apply_properties(description);
	if (!havok_volume_corner_is_close(bounds.minimum, description->bounds.minimum, 1e-4f) ||
		!havok_volume_corner_is_close(bounds.maximum, description->bounds.maximum, 1e-4f))
	{
		bounds.minimum = description->bounds.minimum;
		bounds.maximum = description->bounds.maximum;
		havok_volume_update_overlaps(&bounds);
	}
}

// @retail 0x30b080
void c_havok_query_bounds_volume::havok_bounds_volume_set_corners(__m128 const *replacement_bounds)
{
	s_havok_query_volume_bounds *kept = &bounds;
	kept->minimum = replacement_bounds[0];
	kept->maximum = replacement_bounds[1];
	havok_volume_update_overlaps(kept);
}
