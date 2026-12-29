// @flags /O2 /GL- /GX
// Casts a sphere against a wrapped collection when the caller supplies the collection first.
// This is the cast of the sphere welder, the agent that filters out duplicate contacts between neighboring shapes.
// The wrapper holds a tree, and the tree holds the collection. The welder casts the sphere against that tree.
// The cast for a pair without an agent is in physlib_sphere_welder_reverse_queries.cpp.
#include "physlib_agent_queries.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_reversed_cast.h"

// Reverses the cast so the welding agent can cast the sphere against the tree inside the wrapper.
// To report hits in the caller's frame, the hit collector moves each point by the original displacement times
// the hit fraction. It also reverses the normal and swaps the bodies back.
// The optional start collector does the same with the signed gap in place of the fraction.
// @retail 0x2fb790
void c_physlib_tree_linear_cast::physlib_reversed_sphere_welder_cast(
	void const *wrapper_body, void const *sphere_body, void const *input, void *collector, void *start_collector)
{
	// The generic cast supplies a path and a body whose shape wraps the tree.
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector hit_collector(query->displacement, collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	if (start_collector)
	{
		c_physlib_flip_cast_collector start_contact_collector(query->displacement, start_collector);
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		physlib_tree_agent_linear_cast(sphere_body, &child, &swapped, &hit_collector, &start_contact_collector);
	}
	else
	{
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		physlib_tree_agent_linear_cast(sphere_body, &child, &swapped, &hit_collector, 0);
	}
}
