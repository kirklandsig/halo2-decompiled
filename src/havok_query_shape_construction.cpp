// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object placed by a transform, built
// from a description: its shape, its bounds not yet set, and the transform.
#include "placed_query_shape.h"
#include "havok_components.h"

// Computes bounds for a transformed query shape and updates its overlaps when the placement changes.
// @retail 0x312800
c_havok_placed_query_shape::c_havok_placed_query_shape(s_havok_placed_shape_description const *description)
	: c_havok_overlap_volume((c_havok_referenced_object *)description->collision_shape, 2)
{
	bounds.havok_query_bounds_reset();
	list.filter_key = description->collision_filter;
	s_havok_collidable_body &state = body;
	state.placement = (long)&bounds;
	shape_kind = ((c_havok_query_volume_shape *)((c_havok_world_object *)this)->body.shape)->slot_5();
	((hkTransform &)transform).set((hkTransform const &)description->transform);
}
