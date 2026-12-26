// @flags /O2 /GL-
// A placed query shape takes its filter and properties from a description. A change in placement
// beyond the transform tolerance requires a world and updates its bounds and overlaps.

#include "placed_query_shape.h"
#include "havok_components.h"
#include "havok_class_descriptors.h"

// Small changes leave the stored transform intact, so later comparisons use the last accepted pose.
// @retail 0x312790
void c_havok_placed_query_shape::havok_query_shape_apply_description(s_havok_placed_shape_description const *description)
{
	((c_havok_object_property_view *)this)->havok_world_object_apply_properties(description);
	if (!description->transform.equal_within(transform, 1e-4f).value)
	{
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

void c_havok_overlap_volume::slot_9()
{
	callback_empty();
}

void c_havok_placed_query_shape::get_bounds(__m128 *out) const
{
	havok_query_shape_get_bounds((s_havok_query_volume_bounds *)out);
}
#endif
