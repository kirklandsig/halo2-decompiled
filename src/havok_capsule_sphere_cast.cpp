// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries for a capsule and a sphere, in that order. Each runs the
// query for a sphere and a capsule and turns the results back to the order of the caller.
#include "sphere_capsule_pair.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
void __cdecl havok_sphere_capsule_closest_points(void const *a, void const *b, void const *input, void *collector);

// Passes the closest points of the pair to the collector, as seen from the capsule's side, without an agent.
// @retail 0x2f0c40
void __cdecl havok_capsule_sphere_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_capsule_closest_points(b, a, input, &flipped);
}

// Moves the sphere against the capsule instead of the capsule against the sphere: the direction of the path
// is turned around, and each collector is wrapped in one that turns its results back. The second collector
// may be missing.
// @retail 0x2f0ca0
void __cdecl havok_capsule_sphere_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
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

// Updates the contact of the pair and turns around the normals of the contacts that this call adds.
// @retail 0x2f0da0
void c_havok_capsule_sphere_agent::process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	int i = collector->hits->size;
	havok_sphere_capsule_update_contact(b, a, input, collector);
	for (; i < collector->hits->size; i++)
	{
		__m128 *normal = &collector->hits->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
