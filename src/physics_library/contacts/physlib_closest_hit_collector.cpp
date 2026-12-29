// @flags /O2 /GL-
// Keeping the nearest hit of a query.
#include "physlib_closest_hit_collector.h"

// Keeps the hit with the smallest signed separation, so the deepest overlap wins.
// early_out is the separation limit that a closest point query can use. The first hit sets it.
// Each closer hit replaces the stored hit and lowers early_out.
// @retail 0x301a00
void c_physlib_closest_hit_collector::add_hit(const s_physlib_closest_hit *candidate)
{
	if (!has_hit || candidate->position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] < hit.position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane])
	{
		has_hit = true;
		hit.position = candidate->position;
		hit.normal = candidate->normal;
		early_out = candidate->position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
	}
}
