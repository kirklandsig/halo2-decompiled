// @flags /O2 /GL-
// A placed query shape takes its filter, properties and pose from a description.
// This file also supplies a volume destructor, the type descriptors for overlap volumes and
// placed shapes, and the PC callbacks for the overlap volume interface.

#include "placed_query_shape.h"
#include "havok_components.h"
#include "havok_class_descriptors.h"

#define k_havok_query_pose_tolerance 1e-4f

// Replaces the filter and properties while keeping the collision shape and broad phase type.
// A change in placement beyond the transform tolerance requires a world and updates the bounds
// and overlaps. Small changes leave the stored transform intact, so later comparisons use the
// last accepted pose.
// @retail 0x312790
void c_havok_placed_query_shape::havok_query_shape_apply_description(s_havok_placed_shape_description const *description)
{
	((c_havok_object_property_view *)this)->havok_world_object_apply_properties(description);
	if (!description->transform.equal_within(transform, k_havok_query_pose_tolerance).value)
	{
		// hkTransform and the description both store three rotation columns followed by translation.
		query_shape_set_transform((hkTransform const &)description->transform);
	}
}

#include "observed_query_volume.h"

// The disposer calls the destructor generated for the base in havok_transform_query_volume.h.
// This view of c_havok_transform_volume_base declares the destructor explicitly to match the original's code.
#define c_havok_transform_volume_base_view c_havok_transform_volume_base
class c_havok_transform_volume_base_view : public c_havok_observed_query_volume
{
public:
	virtual ~c_havok_transform_volume_base_view();
};

class c_havok_transform_volume_disposer : public c_havok_transform_volume_base_view
{
};
#undef c_havok_transform_volume_base_view

// @retail 0x3127d0 deleting c_havok_transform_volume_disposer

void *c_havok_overlap_volume::get_type_descriptor()
{
	return havok_query_volume_get_class();
}

void *c_havok_placed_query_shape::get_type_descriptor()
{
	return havok_placed_shape_get_class();
}

#if GAME_BUILD
// The PC version supplies the virtual methods the world calls through the overlap volume interface.
void callback_empty();

// The base volume does nothing in slot 9. The event that triggers it is unknown.
void c_havok_overlap_volume::empty_overlap_callback()
{
	callback_empty();
}

// Computes the volume's bounds and writes them to out.
// The output vectors are the minimum and maximum corners, in that order.
void c_havok_placed_query_shape::get_bounds(__m128 *out) const
{
	havok_query_shape_get_bounds((s_havok_query_volume_bounds *)out);
}
#endif
