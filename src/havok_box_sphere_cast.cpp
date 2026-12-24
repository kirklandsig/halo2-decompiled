// @flags /O2 /GL- /GX
// Havok (third-party physics library): closest points, casts and contacts of a box and a sphere, in that
// order. Each runs the query for a sphere and a box with the two sides swapped and turns the results back.
#include "sphere_box_pair.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

void __cdecl havok_sphere_box_closest_points(void const *a, void const *b, void const *input, void *collector);

// Passes the contact of a box and a sphere to the collector, for a pair that has no agent.
// @retail 0x2f2640
void __cdecl havok_box_sphere_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_box_closest_points(b, a, input, &flipped);
}

// Casts a box along the direction of the input against a sphere. The sides are swapped, so the direction is
// reversed too. The second collector may be null.
// @retail 0x2f26a0
void __cdecl havok_box_sphere_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_pair_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_pair_linear_cast(b, a, &swapped, &first, 0);
	}
}

// Brings the contact of the pair up to date and adds it to the collector. Only the normals of the hits added
// here are reversed; those that were in the list before are left alone.
// @retail 0x2f27a0
void c_havok_box_sphere_agent::process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	int i = collector->hits->size;
	havok_sphere_box_agent_update(b, a, input, collector);
	for (; i < collector->hits->size; i++)
	{
		__m128 *normal = &collector->hits->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
