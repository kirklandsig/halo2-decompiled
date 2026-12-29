// @flags /O2 /GL- /GX
// A placed query volume starts with the shape, filter and transform from its description.
// Both corners of its bounds start at the origin with 1e30 in the fourth lane.

#include "placed_query_shape.h"
#include "havok_components.h"

// @retail 0x312800
c_havok_placed_query_volume::c_havok_placed_query_volume(s_havok_placed_shape_description const *description)
	: c_havok_overlap_volume((c_havok_referenced_object *)description->collision_shape, k_havok_broadphase_volume_kind)
{
	bounds.havok_query_bounds_reset();
	list.collision_filter = description->collision_filter;
	s_havok_collidable_body &state = body;
	// Queries read this address as an s_havok_query_placement (havok_query_transform.h), which has two
	// vectors before its transform. The two bounds occupy those slots here.
	state.placement = (long)&bounds;
	// The body holds a general shape reference. The query interface supplies its kind.
	shape_kind = ((c_havok_query_volume_shape *)body.shape)->shape_kind();
	// Both transforms store three rotation columns followed by a translation.
	((hkTransform &)transform).set((hkTransform const &)description->transform);
}
