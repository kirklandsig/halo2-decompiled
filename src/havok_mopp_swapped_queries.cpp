// @flags /O2 /GL- /GX
// Reversed MOPP queries put the tree second for the search, then restore the
// caller's body order and contact normals when reporting hits.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_mopp_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// Reverse the path and use the original direction to map hits back to the moving body.
// The optional second collector receives contacts at the start of the cast.
// @retail 0x2eb7d0
void __cdecl havok_mopp_query_linear_cast_swapped(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_mopp_query_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_mopp_query_linear_cast(b, a, &swapped, &first, 0);
	}
}

// @retail 0x2eb8d0
void c_havok_mopp_pair_agent_swapped::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_agent_penetrations(b, a, input, &swapped);
}

// @retail 0x2eb930
void c_havok_mopp_pair_agent_swapped::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_tree_agent_closest_points(b, a, input, &flipped);
}

// Only contacts appended by this query need their normals reversed.
// @retail 0x2eb990
void c_havok_reversed_bounded_agent::process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	int i = collector->hits->size;
	havok_tree_agent_collect_contacts(b, a, input, collector);
	for (; i < collector->hits->size; i++)
	{
		__m128 *normal = &collector->hits->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// The pair agent uses the same reversed path and collectors as havok_mopp_query_linear_cast_swapped.
// @retail 0x2eb9f0
void c_havok_mopp_pair_agent_swapped::linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_tree_agent_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_tree_agent_linear_cast(b, a, &swapped, &first, 0);
	}
}
