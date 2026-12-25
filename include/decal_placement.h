/* Placing decals, the pictures that lie over the surfaces of a level. */

#ifndef DECAL_PLACEMENT_H
#define DECAL_PLACEMENT_H

#include "base_definitions.h"

union point3f;
struct s_effect_source;
union vector3f;

/* Uses the supplied hit or traces along the vector if the hit is missing or on an object. */
void __fastcall decal_place_at_point(
	point3f const *point, s_effect_source *source, long tag_index, vector3f const *vector, real radius,
	bool deterministic, long sequence_index, long quad_points);

extern bool g_decal_placement_enabled;

#endif
