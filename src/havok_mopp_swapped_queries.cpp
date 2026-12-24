// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_mopp_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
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

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2eb8d0
void c_havok_mopp_pair_agent_swapped::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_agent_penetrations(b, a, input, &swapped);
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2eb930
void c_havok_mopp_pair_agent_swapped::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_tree_agent_closest_points(b, a, input, &flipped);
}

// with the two sides the other way round, the normals of the hits it adds
// flipped back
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

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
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
