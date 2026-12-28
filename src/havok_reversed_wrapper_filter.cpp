// @flags /O2 /GL-
// Passes a change of the collision filter on to the children of a tree wrapped inside the first body.
// A welder is the agent that finds contacts for a wrapped tree. Its reversed form takes the body with
// the wrapper first.
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"

// Ask the tree agent to check its children against the new collision filter.
// The agent expects the tree second and looks up the collection inside it.
// other points to the first field of the other body, which holds its shape pointer.
// The temporary body for the tree keeps the outer body's placement and key.
// @retail 0x2f9e40
void c_havok_bounded_pair_agent::havok_reversed_welder_update_filter(s_havok_tree_body_view const *wrapper_body, s_havok_tree_type_view **other, s_havok_tree_filter_context const *context)
{
	s_havok_tree_body_view tree_body;
	tree_body.placement = wrapper_body->placement;
	tree_body.parent = wrapper_body;
	tree_body.shape = (s_havok_tree_collection_wrapper const *)wrapper_body->shape->inner;
	tree_body.key = wrapper_body->key;
	havok_tree_agent_update_filter(other, &tree_body, context);
}
