// @flags /O2 /GL-
// A box query volume updates its bounds from a description or directly from two corners.
// Applying a description ignores changes within tolerance on every axis. Setting the corners directly
// skips that test. Overlaps change only if the volume is in a world.

#include "placed_query_shape.h"
#include "sphere_box_contact.h"
#include "physlib_matrix_compare.h"

#define k_physlib_query_corner_tolerance 1e-4f

// The mask clears the sign bit in each lane.
extern __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_matrix_lane_count];
#define physlib_vector_absolute_mask g_physlib_vector_absolute_value_mask

// Returns true if no x, y or z coordinate differs by more than the tolerance.
// The comparison ignores the fourth lane.
inline bool physlib_volume_corner_is_close(__m128 const &stored, __m128 const &proposed, float tolerance)
{
	return (_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance),
		_mm_and_ps(_mm_sub_ps(stored, proposed), *(__m128 const *)physlib_vector_absolute_mask))) & k_physlib_vector_xyz_mask) == 0;
}

// c_physlib_box_volume_writer and c_physlib_query_bounds_volume are two names for the same box volume,
// c_contact_query_bounds_volume in physlib_bounds_volume.h. The first applies a description and the
// second takes two corners.
// This view of c_physlib_box_volume_writer inherits the box bounds under the same linker name to match the original's code.
#define c_physlib_box_volume_writer_view c_physlib_box_volume_writer
class c_physlib_box_volume_writer_view : public c_physlib_box_query_volume
{
public:
	void physlib_bounds_volume_apply_description(void const *description);
};
#undef c_physlib_box_volume_writer_view

class c_physlib_query_bounds_volume : public c_physlib_box_query_volume
{
public:
	void physlib_bounds_volume_set_corners(__m128 const *replacement_bounds);
};

// Applies the description's filter and properties to the box. If either corner differs by
// more than the tolerance on any axis, it replaces both corners and updates overlaps
// if the volume belongs to a world.
// @retail 0x30aff0
void c_physlib_box_volume_writer::physlib_bounds_volume_apply_description(void const *info)
{
	c_contact_query_bounds_info const *description = (c_contact_query_bounds_info const *)info;
	((c_physlib_object_property_view *)this)->physlib_world_object_apply_properties(description);
	if (!physlib_volume_corner_is_close(bounds.minimum, description->bounds.minimum,
		k_physlib_query_corner_tolerance) ||
		!physlib_volume_corner_is_close(bounds.maximum, description->bounds.maximum, k_physlib_query_corner_tolerance))
	{
		bounds.minimum = description->bounds.minimum;
		bounds.maximum = description->bounds.maximum;
		physlib_volume_update_overlaps(&bounds);
	}
}

// Replaces both corners without a tolerance test and refreshes overlaps if the box is in a world.
// @retail 0x30b080
void c_physlib_query_bounds_volume::physlib_bounds_volume_set_corners(__m128 const *replacement_bounds)
{
	s_physlib_query_volume_bounds *current_bounds = &bounds;
	current_bounds->minimum = replacement_bounds[0];
	current_bounds->maximum = replacement_bounds[1];
	physlib_volume_update_overlaps(current_bounds);
}
