// @flags /O2 /GL- /GX
// When the tree comes first, these queries exchange the bodies so the search can test the other
// shape against the tree's children. The collectors report points and normals in the caller's order.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_flip_collectors.h"
#include "havok_tree_swapped_distance_and_cast.h"
#include "havok_tree_distance_and_cast.h"

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

// Finds closest points between the tree's children and the other body with the tree first in each result.
// The wrapper moves each point along its normal by the signed separation, then reverses the normal.
// @retail 0x2eb290
void __cdecl havok_tree_query_closest_points_swapped(s_havok_child_query_body const *tree_body, s_havok_child_query_body const *other_body, s_havok_distance_query_input const *input, long point_collector)
{
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)point_collector);
	havok_tree_query_closest_points(other_body, tree_body, input, &collector);
}

// The other shape moves in the opposite direction through the tree. Both collectors shift
// points along the original displacement. The fourth component scales that displacement
// by the hit fraction for a sweep hit and by the signed separation for a starting contact.
// @retail 0x2eb2f0
void __cdecl havok_tree_query_linear_cast_swapped(void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, start_collector);
		havok_tree_query_linear_cast(other_body, tree_body, &swapped, &first, &second);
	}
	else
	{
		havok_tree_query_linear_cast(other_body, tree_body, &swapped, &first, 0);
	}
}

// Casts the other shape through the tree along the reversed path, updating the child agents along the way.
// The optional second collector receives starting contacts within tolerance, shifted by the original
// displacement times their signed separation.
// @retail 0x2eb3f0
void c_havok_reversed_bounded_agent::linear_cast(
	void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, start_collector);
		havok_tree_agent_linear_cast(other_body, tree_body, &swapped, &first, &second);
	}
	else
	{
		havok_tree_agent_linear_cast(other_body, tree_body, &swapped, &first, 0);
	}
}
