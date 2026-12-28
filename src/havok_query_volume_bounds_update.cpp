// @flags /O2 /GL-
// A box query volume updates its bounds from a description or directly from two corners.
// Applying a description ignores changes within tolerance on every axis. Setting the corners directly
// skips that test. Overlaps change only if the volume is in a world.

#include "placed_query_shape.h"
#include "sphere_box_contact.h"
#include "havok_matrix_compare.h"

#define k_havok_query_corner_tolerance 1e-4f

// The mask clears the sign bit in each lane.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[k_havok_matrix_lane_count];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// Returns true if no x, y or z coordinate differs by more than the tolerance.
// The comparison ignores the fourth lane.
inline bool havok_volume_corner_is_close(__m128 const &stored, __m128 const &proposed, float tolerance)
{
	return (_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance),
		_mm_and_ps(_mm_sub_ps(stored, proposed), *(__m128 const *)havok_vector_absolute_mask))) & k_havok_vector_xyz_mask) == 0;
}

// c_havok_box_volume_writer and c_havok_query_bounds_volume are two names for the same box volume,
// c_contact_query_bounds_volume in havok_bounds_volume.h. The first applies a description and the
// second takes two corners.
// This view of c_havok_box_volume_writer inherits the box bounds under the same linker name to match the original's code.
#define c_havok_box_volume_writer_view c_havok_box_volume_writer
class c_havok_box_volume_writer_view : public c_havok_box_query_volume
{
public:
	void havok_bounds_volume_apply_description(void const *description);
};
#undef c_havok_box_volume_writer_view

class c_havok_query_bounds_volume : public c_havok_box_query_volume
{
public:
	void havok_bounds_volume_set_corners(__m128 const *replacement_bounds);
};

// Applies the description's filter and properties to the box. If either corner differs by
// more than the tolerance on any axis, it replaces both corners and updates overlaps
// if the volume belongs to a world.
// @retail 0x30aff0
void c_havok_box_volume_writer::havok_bounds_volume_apply_description(void const *info)
{
	c_contact_query_bounds_info const *description = (c_contact_query_bounds_info const *)info;
	((c_havok_object_property_view *)this)->havok_world_object_apply_properties(description);
	if (!havok_volume_corner_is_close(bounds.minimum, description->bounds.minimum, k_havok_query_corner_tolerance) ||
		!havok_volume_corner_is_close(bounds.maximum, description->bounds.maximum, k_havok_query_corner_tolerance))
	{
		bounds.minimum = description->bounds.minimum;
		bounds.maximum = description->bounds.maximum;
		havok_volume_update_overlaps(&bounds);
	}
}

// Replaces both corners without a tolerance test and refreshes overlaps if the box is in a world.
// @retail 0x30b080
void c_havok_query_bounds_volume::havok_bounds_volume_set_corners(__m128 const *replacement_bounds)
{
	s_havok_query_volume_bounds *current_bounds = &bounds;
	current_bounds->minimum = replacement_bounds[0];
	current_bounds->maximum = replacement_bounds[1];
	havok_volume_update_overlaps(current_bounds);
}
