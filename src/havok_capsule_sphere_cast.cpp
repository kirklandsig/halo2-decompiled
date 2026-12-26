// @flags /O2 /GL- /GX
// Havok (third-party physics library): finds the closest points of a capsule and a sphere, casts the capsule
// against the sphere and updates the contact between them. Each runs the routine that takes the sphere first.
// The two queries turn the results back to the order of the caller. The contact update reverses only the new
// normal and leaves the point on the capsule.
#include "sphere_capsule_pair.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_capsule_sphere_cast.h"
#include "havok_pair_linear_cast.h"
#include "havok_sphere_capsule_queries.h"

// Reports the closest points of a capsule and a sphere to the collector without an agent.
// The sphere-first query supplies the point on the capsule. The reversed collector moves it to
// the sphere and reverses the normal.
// @retail 0x2f0c40
void __cdecl havok_capsule_sphere_closest_points(void const *capsule_body, void const *sphere_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_capsule_closest_points(sphere_body, capsule_body, input, &flipped);
}

// Casts the capsule against the sphere by sweeping the sphere along the reversed path.
// The collectors shift hits by the original displacement scaled by the hit fraction for sweep hits
// or the signed separation for starting contacts. The starting contact collector is optional.
// @retail 0x2f0ca0
void __cdecl havok_capsule_sphere_linear_cast(void const *capsule_body, void const *sphere_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector flipped_collector(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector flipped_start_collector(query->direction, start_collector);
		havok_pair_linear_cast(sphere_body, capsule_body, &swapped, &flipped_collector, &flipped_start_collector);
	}
	else
	{
		havok_pair_linear_cast(sphere_body, capsule_body, &swapped, &flipped_collector, 0);
	}
}

// Updates the contact between the capsule and the sphere. If the sphere-first update adds a contact,
// it reverses the new normal but leaves the point on the capsule and all earlier contacts untouched.
// @retail 0x2f0da0
void c_havok_capsule_sphere_agent::process_contacts(void const *capsule_body, void const *sphere_body, void const *input, s_havok_collision_output *collector)
{
	int i = collector->points->count;
	havok_sphere_capsule_update_contact(sphere_body, capsule_body, input, collector);
	for (; i < collector->points->count; i++)
	{
		__m128 *normal = &collector->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
