// @flags /O2 /GL-
// Havok (third-party physics library): keeping the nearest hit of a query.
#include "havok_closest_hit_collector.h"

// Keeps the candidate if it is the first hit or nearer than the one kept, and lowers early_out to its
// distance. Distances are in the fourth term of the position.
// @retail 0x301a00
void c_havok_closest_hit_collector::add_hit(const s_havok_closest_hit *candidate)
{
	if (!has_hit || candidate->position.m128_f32[3] < hit.position.m128_f32[3])
	{
		has_hit = true;
		hit.position = candidate->position;
		hit.normal = candidate->normal;
		early_out = candidate->position.m128_f32[3];
	}
}
