// @flags /O2 /GL- /GX
// When the tree comes first, these queries exchange the bodies so the search can test the other
// shape against the tree's children. The collectors report points and normals in the caller's order.
#include "bounded_pair_queries.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_flip_collectors.h"
#include "physlib_tree_swapped_distance_and_cast.h"
#include "physlib_tree_distance_and_cast.h"

// Finds closest points between the tree's children and the other body with the tree child first in each result.
// The wrapper moves each point along its normal by the signed separation, then reverses the normal.
// @retail 0x2eb290
void __cdecl physlib_tree_query_closest_points_swapped(s_physlib_child_query_body const *tree_body, s_physlib_child_query_body const *other_body, s_physlib_distance_query_input const *input, long point_collector)
{
	c_physlib_flip_point_collector collector((c_physlib_collision_point_collector *)point_collector);
	physlib_tree_query_closest_points(other_body, tree_body, input, &collector);
}

// Sweeps the tree against the other shape by moving that shape through the tree the opposite way.
// Both collectors shift points along the original displacement. The fourth component of the reported
// position scales that displacement: the hit fraction for a sweep hit and the signed separation for
// a starting contact.
// @retail 0x2eb2f0
void __cdecl physlib_tree_query_linear_cast_swapped(void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector first(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector second(query->displacement, start_collector);
		physlib_tree_query_linear_cast(other_body, tree_body, &swapped, &first, &second);
	}
	else
	{
		physlib_tree_query_linear_cast(other_body, tree_body, &swapped, &first, 0);
	}
}

// Casts the other shape through the tree along the reversed path after updating the child agents.
// The optional second collector receives starting contacts within tolerance, shifted by the original
// displacement times their signed separation.
// @retail 0x2eb3f0
void c_physlib_reversed_bounded_agent::linear_cast(
	void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector first(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector second(query->displacement, start_collector);
		physlib_tree_agent_linear_cast(other_body, tree_body, &swapped, &first, &second);
	}
	else
	{
		physlib_tree_agent_linear_cast(other_body, tree_body, &swapped, &first, 0);
	}
}
