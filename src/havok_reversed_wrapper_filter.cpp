// @flags /O2 /GL-
// Havok updates collision filters for the children of a collection inside two shape wrappers.
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"

// The tree agent expects the tree second and looks up the collection inside it.
// The temporary body for the tree keeps the outer body's placement and key.
// @retail 0x2f9e40
void c_havok_bounded_pair_agent::havok_reversed_welder_update_filter(s_havok_tree_body_view const *description, s_havok_tree_type_view **other, s_havok_tree_filter_context const *context)
{
	s_havok_tree_body_view wrapped;
	wrapped.placement = description->placement;
	wrapped.parent = description;
	wrapped.shape = (s_havok_tree_collection_wrapper const *)description->shape->inner;
	wrapped.key = description->key;
	havok_tree_agent_update_filter(other, &wrapped, context);
}
