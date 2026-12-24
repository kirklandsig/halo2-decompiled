// @flags /O2 /GL- /GX
// The collision tests expect the capsule first. When the triangle comes first, these queries
// exchange the shapes and report contacts with normals pointing from the capsule to the triangle.
#include "havok_capsule_triangle.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

void __cdecl havok_capsule_triangle_closest_points(void const *a, void const *b, void const *input, void *collector);

// The collector moves the closest point from the triangle to the capsule along the contact normal.
// @retail 0x2f78b0
void __cdecl havok_triangle_capsule_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_capsule_triangle_closest_points(b, a, input, &flipped);
}

// Sweeping the triangle is equivalent to moving the capsule in the opposite direction.
// Both collectors use the original direction to adjust hit positions. The optional second
// collector receives contacts within tolerance at the start of the sweep.
// @retail 0x2f7910
void __cdecl havok_triangle_capsule_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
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

// The update appends up to three contacts. Only their normals change sign, so earlier hits
// in the same array keep their original orientation.
// @retail 0x2f7a10
void c_havok_triangle_capsule_agent::process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	int i = collector->hits->size;
	havok_capsule_triangle_agent_update(b, a, input, collector);
	for (; i < collector->hits->size; i++)
	{
		__m128 *normal = &collector->hits->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
