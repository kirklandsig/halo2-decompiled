// @flags /O2 /GL-
// A placed query volume takes its filter, properties and pose from a description.
// This file also supplies a volume destructor and the type descriptors for overlap volumes and
// placed volumes.

#include "placed_query_shape.h"
#include "physlib_components.h"
#include "physlib_class_descriptors.h"

#define k_physlib_query_pose_tolerance 1e-4f

// Replaces the filter and properties while keeping the collision shape and broad phase type.
// A change in placement beyond the transform tolerance requires a world and updates the bounds
// and overlaps. Small changes leave the stored transform intact, so later comparisons use the
// last accepted pose.
// @retail 0x312790
void c_physlib_placed_query_volume::physlib_query_shape_apply_description(s_physlib_placed_shape_description const *description)
{
	((c_physlib_object_property_view *)this)->physlib_world_object_apply_properties(description);
	if (!description->transform.equal_within(transform, k_physlib_query_pose_tolerance).value)
	{
		// s_physlib_pose and the description both store three rotation columns followed by translation.
		query_shape_set_transform((s_physlib_pose const &)description->transform);
	}
}

#include "observed_query_volume.h"

// c_physlib_transform_volume_disposer is empty and no other code uses it. It is here for its deleting
// destructor, which the compiler generates and the mark below names. That function calls the destructor
// generated for the base in physlib_transform_query_volume.h, then frees the memory if asked to.
// This view of c_physlib_transform_volume_base declares the destructor explicitly to match the original's code.
#define c_physlib_transform_volume_base_view c_physlib_transform_volume_base
class c_physlib_transform_volume_base_view : public c_physlib_observed_query_volume
{
public:
	virtual ~c_physlib_transform_volume_base_view();
};

class c_physlib_transform_volume_disposer : public c_physlib_transform_volume_base_view
{
};
#undef c_physlib_transform_volume_base_view

// @retail 0x3127d0 deleting c_physlib_transform_volume_disposer

void *c_physlib_overlap_volume::get_type_descriptor()
{
	return physlib_query_volume_get_class();
}

void *c_physlib_placed_query_volume::get_type_descriptor()
{
	return physlib_placed_shape_get_class();
}
