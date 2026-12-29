// @flags /O2 /GL- /GX
// Reversed MOPP queries put the tree second for the search, then restore the
// caller's body order and contact normals when reporting hits. A MOPP stores a collision tree
// as a sequence of commands. Reversed tree agents also share the code here that turns
// newly appended contact normals back to the caller's order.
#include "bounded_pair_queries.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_mopp_swapped_queries.h"
#include "physlib_mopp_cast.h"

// Casts the first body, which has the tree, against the second. The search keeps the tree still and moves the
// other body along the reversed path. To put each sweep hit back in the caller's frame, the collector adds
// the original displacement times the fraction of the path traveled.
// The optional second collector uses the signed separation in place of the fraction for starting contacts.
// @retail 0x2eb7d0
void __cdecl physlib_mopp_query_linear_cast_swapped(void const *mopp_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query reversed_query;
	physlib_pair_reverse_cast_query(&reversed_query, query);
	c_physlib_flip_cast_collector reversed_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector reversed_start_collector(query->displacement, start_collector);
		physlib_mopp_query_linear_cast(other_body, mopp_body, &reversed_query, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		physlib_mopp_query_linear_cast(other_body, mopp_body, &reversed_query, &reversed_collector, 0);
	}
}

// Reports overlapping bodies from the first body's tree in the caller's order.
// @retail 0x2eb8d0
void c_physlib_mopp_pair_agent_swapped::get_penetrations(void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector reversed_collector(collector);
	physlib_tree_agent_penetrations(other_body, tree_body, input, &reversed_collector);
}

// Reports closest points from the first body's tree in the caller's order.
// @retail 0x2eb930
void c_physlib_mopp_pair_agent_swapped::get_closest_points(void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector reversed_collector(collector);
	physlib_tree_agent_closest_points(other_body, tree_body, input, &reversed_collector);
}

// Appends the contacts found with the bodies swapped and turns their normals back to the caller's order.
// Only contacts appended by this query need their normals reversed.
// @retail 0x2eb990
void c_physlib_reversed_bounded_agent::process_collision(void const *tree_body, void const *other_body, void const *input, s_physlib_collision_output *collision_output)
{
	int point_index = collision_output->points->count;
	physlib_tree_agent_collect_contacts(other_body, tree_body, input, collision_output);
	for (; point_index < collision_output->points->count; point_index++)
	{
		__m128 *normal = &collision_output->points->data[point_index].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

// Casts the first of two MOPP bodies against the second by searching the first body's tree.
// The pair agent uses the same reversed path and collectors as physlib_mopp_query_linear_cast_swapped.
// @retail 0x2eb9f0
void c_physlib_mopp_pair_agent_swapped::linear_cast(void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query reversed_query;
	physlib_pair_reverse_cast_query(&reversed_query, query);
	c_physlib_flip_cast_collector reversed_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector reversed_start_collector(query->displacement, start_collector);
		physlib_tree_agent_linear_cast(other_body, tree_body, &reversed_query, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		physlib_tree_agent_linear_cast(other_body, tree_body, &reversed_query, &reversed_collector, 0);
	}
}
