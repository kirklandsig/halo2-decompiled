// @flags /O2 /GL-
// Havok (third-party physics library): keeping the closest hit (its
// distance in the first vector's w).
#include "havok_closest_hit_collector.h"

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
