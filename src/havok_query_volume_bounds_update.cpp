// @flags /O2 /GL-
// Havok (third-party physics library): an object with bounds of its own set
// from a description, when they moved by more than a small tolerance, or set
// directly; either way its overlaps are brought up to date.
#include "placed_query_shape.h"

// every bit but the sign bit, in four lanes
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// whether the first three terms of two vectors are the same within a
// tolerance
inline bool havok_volume_corner_is_close(__m128 const &a, __m128 const &b, float tolerance)
{
	return (_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance),
		_mm_and_ps(_mm_sub_ps(a, b), *(__m128 const *)havok_vector_absolute_mask))) & 7) == 0;
}

// the object as callers in the game and in Havok see it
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

// Applies the volume properties and refreshes overlaps if either corner moves beyond tolerance.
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

// Replaces both corners of the query volume and updates its overlaps.
// @retail 0x30b080
void c_havok_query_bounds_volume::havok_bounds_volume_set_corners(__m128 const *replacement_bounds)
{
	s_havok_query_volume_bounds *kept = &bounds;
	kept->minimum = replacement_bounds[0];
	kept->maximum = replacement_bounds[1];
	havok_volume_update_overlaps(kept);
}
