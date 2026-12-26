// @flags /O2 /GL-
// Havok (third-party physics library): keeping the nearest hit of a query.
#include "havok_closest_hit_collector.h"

// The first hit sets early_out. Only a smaller signed separation replaces it, so the deepest overlap wins.
// @retail 0x301a00
void c_havok_closest_hit_collector::add_hit(const s_havok_closest_hit *candidate)
{
	if (!has_hit || candidate->position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] < hit.position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane])
	{
		has_hit = true;
		hit.position = candidate->position;
		hit.normal = candidate->normal;
		early_out = candidate->position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
	}
}
