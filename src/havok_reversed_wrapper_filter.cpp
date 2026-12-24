// @flags /O2 /GL-
// Havok (third-party physics library): bringing the objects kept for a
// doubly wrapped collection's children up to date (0x2e9210), through a
// description of the inner wrapper.
#include "bounded_2e9530.h"
#include "child_refresh_2e9210.h"

// Refreshes the child agents for the first wrapped shape with the two bodies in reverse order.
// @retail 0x2f9e40
void c_havok_bounded_pair_agent::havok_reversed_welder_update_filter(s_havok_tree_body_view const *description, s_havok_tree_type_view **other, s_havok_tree_filter_context const *context)
{
	s_havok_tree_body_view wrapped;
	wrapped.field_8 = description->field_8;
	wrapped.parent = description;
	wrapped.shape = (s_havok_tree_collection_wrapper const *)description->shape->inner;
	wrapped.field_4 = description->field_4;
	havok_tree_agent_update_filter(other, &wrapped, context);
}
